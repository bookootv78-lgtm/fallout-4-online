#!/usr/bin/env python3
"""Fallout 4 Online: where a bot player may stand and walk in Diamond City's market (common/MarketWalk.h's table).

A bot player has no game, so it knows no walls and no ground. This reads them from the game's own master file once,
on a PC that has the game, and prints a small table: the place `coc DiamondCityOrigin` puts a player (the start of
every player: src/game/AltStart.cpp), and places around it joined by straight walks that stay on the game's navmesh.

    python marketwalk.py "C:\\...\\Fallout 4\\Data\\Fallout4.esm" [--out market-walk.json]
    python marketwalk.py --header market-walk.json > common/MarketWalkTable.h     (needs no game: the table as C++)

Nothing of the game's data is copied but those few coordinates. Read only: the master file is never written.
"""
import json
import math
import struct
import sys
import zlib

WORLD_EDID = "DiamondCity"
CELL_EDID = "DiamondCityOrigin"
COC_MARKER = 0x00000032      # COCMarkerHeading
SPACING = 260.0              # between two places
REACH = 2600.0               # no place further than this from the start
MAX_NODES = 40
EDGE_MAX = 900.0             # no walk longer than this
BODY = 28.0                  # half a person's width: a walk keeps this much navmesh either side
STEP = 16.0
Z_JUMP = 28.0                # between two samples of a walk
Z_OFF = 18.0                 # a walk's ground from the straight line between its ends


def records(buf, start, end):
    """(kind, type, flags, formid, data_start, data_end, grup_label, grup_type) for each record or group."""
    at = start
    while at + 24 <= end:
        typ = buf[at:at + 4]
        size, = struct.unpack_from("<I", buf, at + 4)
        if typ == b"GRUP":
            label, gtype = struct.unpack_from("<Ii", buf, at + 8)
            yield ("G", typ, 0, 0, at + 24, at + size, label, gtype)
            at += size
        else:
            flags, formid = struct.unpack_from("<II", buf, at + 8)
            yield ("R", typ, flags, formid, at + 24, at + 24 + size, 0, 0)
            at += 24 + size


def fields(buf, start, end, flags):
    data = buf[start:end]
    if flags & 0x00040000:
        data = zlib.decompress(data[4:])
    at, big = 0, None
    while at + 6 <= len(data):
        typ = bytes(data[at:at + 4])
        size, = struct.unpack_from("<H", data, at + 4)
        at += 6
        if typ == b"XXXX":
            big, = struct.unpack_from("<I", data, at)
            at += size
            continue
        if big is not None:
            size, big = big, None
        yield typ, bytes(data[at:at + size])
        at += size


def edid(buf, start, end, flags):
    for typ, data in fields(buf, start, end, flags):
        if typ == b"EDID":
            return data.rstrip(b"\0").decode("latin-1")
    return ""


def parse_navmesh(data):
    """(vertices, triangles) of an NVNM field. The triangle's size is checked, not assumed."""
    world, = struct.unpack_from("<I", data, 8)
    at = 16
    count, = struct.unpack_from("<I", data, at)
    at += 4
    verts = [struct.unpack_from("<3f", data, at + 12 * i) for i in range(count)]
    at += 12 * count
    tris_n, = struct.unpack_from("<I", data, at)
    at += 4
    for size in (21, 16, 20, 22, 24):
        if at + tris_n * size + 4 > len(data):
            continue
        tris = [struct.unpack_from("<3H", data, at + size * i) for i in range(tris_n)]
        if all(v < count for t in tris for v in t):
            links, = struct.unpack_from("<I", data, at + tris_n * size)
            if links < 200000:
                return verts, tris, size, world
    raise ValueError("navmesh triangles of an unknown size")


def read_master(path):
    with open(path, "rb") as f:
        buf = memoryview(f.read())
    out = {"cocs": [], "meshes": [], "cell": None, "world": None, "refs": 0}
    world_group = None
    for kind, typ, flags, formid, a, b, label, gtype in records(buf, 0, len(buf)):
        if kind == "G" and gtype == 0 and struct.pack("<I", label) == b"WRLD":
            last = None
            for k2, t2, f2, id2, a2, b2, l2, g2 in records(buf, a, b):
                if k2 == "R" and t2 == b"WRLD":
                    last = id2 if edid(buf, a2, b2, f2) == WORLD_EDID else None
                elif k2 == "G" and g2 == 1 and last is not None and l2 == last:
                    world_group = (a2, b2)
                    out["world"] = last
            break
    if world_group is None:
        raise SystemExit("no worldspace called " + WORLD_EDID + " in this file")

    def walk(a, b, cell):
        for kind, typ, flags, formid, a2, b2, label, gtype in records(buf, a, b):
            if kind == "G":
                walk(a2, b2, cell)
                continue
            if typ == b"CELL":
                cell = {"id": formid, "edid": "", "grid": None}
                for t, d in fields(buf, a2, b2, flags):
                    if t == b"EDID":
                        cell["edid"] = d.rstrip(b"\0").decode("latin-1")
                    elif t == b"XCLC":
                        cell["grid"] = struct.unpack_from("<2i", d, 0)
                if cell["edid"] == CELL_EDID:
                    out["cell"] = cell
                cell_of[0] = cell
            elif typ == b"REFR":
                out["refs"] += 1
                base, place = None, None
                for t, d in fields(buf, a2, b2, flags):
                    if t == b"NAME":
                        base, = struct.unpack_from("<I", d, 0)
                    elif t == b"DATA" and len(d) >= 24:
                        place = struct.unpack_from("<6f", d, 0)
                if base == COC_MARKER and place:
                    out["cocs"].append({"ref": formid, "cell": dict(cell_of[0] or {}), "at": place})
            elif typ == b"NAVM":
                for t, d in fields(buf, a2, b2, flags):
                    if t == b"NVNM":
                        verts, tris, size, world = parse_navmesh(d)
                        out["meshes"].append((formid, verts, tris))
                        out["triangle_size"] = size

    cell_of = [None]
    walk(world_group[0], world_group[1], None)
    return out


class Ground:
    """The navmeshes as one ground: which triangle is under a point, and how high it is there."""

    def __init__(self, meshes):
        self.tris = []
        key_of = {}
        for _, verts, tris in meshes:
            for t in tris:
                p = [verts[i] for i in t]
                area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1])
                if abs(area) < 1e-3:
                    continue
                self.tris.append(p)
        self.grid = {}
        self.cell = 256.0
        for n, p in enumerate(self.tris):
            x0 = int(math.floor(min(v[0] for v in p) / self.cell))
            x1 = int(math.floor(max(v[0] for v in p) / self.cell))
            y0 = int(math.floor(min(v[1] for v in p) / self.cell))
            y1 = int(math.floor(max(v[1] for v in p) / self.cell))
            for gx in range(x0, x1 + 1):
                for gy in range(y0, y1 + 1):
                    self.grid.setdefault((gx, gy), []).append(n)
        # Triangles that share an edge (the same two corners, to a unit) are one ground.
        edges = {}
        for n, p in enumerate(self.tris):
            k = [key_of.setdefault((round(v[0]), round(v[1]), round(v[2])), len(key_of)) for v in p]
            for i in range(3):
                edges.setdefault(frozenset((k[i], k[(i + 1) % 3])), []).append(n)
        self.next = [[] for _ in self.tris]
        for both in edges.values():
            for i in both:
                for j in both:
                    if i != j:
                        self.next[i].append(j)
        self.part = None

    def under(self, x, y, near_z=None, part=True):
        """(height, triangle) under the point; the nearest in height to near_z when there are floors above each other."""
        best = None
        for n in self.grid.get((int(math.floor(x / self.cell)), int(math.floor(y / self.cell))), ()):
            if part and self.part is not None and n not in self.part:
                continue
            a, b, c = self.tris[n]
            det = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / det
            v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / det
            w = 1.0 - u - v
            if u < -1e-4 or v < -1e-4 or w < -1e-4:
                continue
            z = u * a[2] + v * b[2] + w * c[2]
            if best is None or (near_z is not None and abs(z - near_z) < abs(best[0] - near_z)) or (near_z is None and z > best[0]):
                best = (z, n)
        return best

    def keep_part_of(self, triangle):
        seen, todo = {triangle}, [triangle]
        while todo:
            for j in self.next[todo.pop()]:
                if j not in seen:
                    seen.add(j)
                    todo.append(j)
        self.part = seen

    def roomy(self, x, y, z):
        for dx, dy in ((BODY, 0), (-BODY, 0), (0, BODY), (0, -BODY)):
            g = self.under(x + dx, y + dy, z)
            if g is None or abs(g[0] - z) > Z_JUMP:
                return False
        return True

    def walk(self, p, q):
        """A straight walk from p to q stays on the ground, with room either side and no step up or down."""
        dx, dy = q[0] - p[0], q[1] - p[1]
        length = math.hypot(dx, dy)
        if length < 1.0:
            return False
        nx, ny = -dy / length * BODY, dx / length * BODY
        steps = max(2, int(length / STEP))
        last = p[2]
        for i in range(steps + 1):
            f = i / steps
            x, y = p[0] + dx * f, p[1] + dy * f
            g = self.under(x, y, last)
            if g is None or abs(g[0] - last) > Z_JUMP or abs(g[0] - (p[2] + (q[2] - p[2]) * f)) > Z_OFF:
                return False
            last = g[0]
            for sx, sy in ((nx, ny), (-nx, -ny)):
                s = self.under(x + sx, y + sy, last)
                if s is None or abs(s[0] - last) > Z_JUMP:
                    return False
        return True


def build(master):
    ground = Ground(master["meshes"])
    cell = master["cell"]
    note = ""
    start = None
    mine = [c for c in master["cocs"] if cell and c["cell"].get("id") == cell["id"]]
    if mine:
        start = list(mine[0]["at"])
        note = "the cell's COC marker"
    elif cell and cell["grid"] is not None:
        start = [cell["grid"][0] * 4096 + 2048.0, cell["grid"][1] * 4096 + 2048.0, None, 0, 0, 0]
        note = "no COC marker in the cell: its middle (to be checked in a game)"
    else:
        raise SystemExit("the cell " + CELL_EDID + " was not found")
    under = ground.under(start[0], start[1], start[2], part=False)
    if under is None:
        # The nearest ground to the start.
        best = None
        for n, p in enumerate(ground.tris):
            cx, cy, cz = (sum(v[i] for v in p) / 3 for i in range(3))
            d = math.hypot(cx - start[0], cy - start[1]) + (abs(cz - start[2]) if start[2] is not None else 0)
            if best is None or d < best[0]:
                best = (d, n, cx, cy, cz)
        note += "; not over the navmesh: moved %.0f units to the nearest of it" % best[0]
        start[0], start[1] = best[2], best[3]
        under = (best[4], best[1])
    ground.keep_part_of(under[1])
    home = (start[0], start[1], under[0])

    xs = [v[0] for n in ground.part for v in ground.tris[n]]
    ys = [v[1] for n in ground.part for v in ground.tris[n]]
    found = []
    step = 52.0
    gx = math.floor(max(min(xs), home[0] - REACH) / step)
    while gx * step <= min(max(xs), home[0] + REACH):
        gy = math.floor(max(min(ys), home[1] - REACH) / step)
        while gy * step <= min(max(ys), home[1] + REACH):
            x, y = gx * step, gy * step
            # Every floor at this point: the market has walks above each other.
            seen = set()
            for n in ground.grid.get((int(math.floor(x / ground.cell)), int(math.floor(y / ground.cell))), ()):
                if n in ground.part:
                    z = sum(v[2] for v in ground.tris[n]) / 3
                    g = ground.under(x, y, z)
                    if g and g[1] not in seen and ground.roomy(x, y, g[0]):
                        seen.add(g[1])
                        if math.dist((x, y, g[0]), home) <= REACH:
                            found.append((x, y, g[0]))
            gy += 1
        gx += 1
    found.sort(key=lambda p: math.dist(p, home))

    # Places are added outwards from the start, each one a straight walk from one already there: all can be reached.
    nodes = [home]
    grew = True
    while grew and len(nodes) < MAX_NODES:
        grew = False
        for p in found:
            if len(nodes) >= MAX_NODES:
                break
            if any(math.dist(p, q) < SPACING for q in nodes):
                continue
            if any(math.dist(p, q) <= EDGE_MAX and ground.walk(q, p) and ground.walk(p, q) for q in nodes):
                nodes.append(p)
                grew = True
    edges = []
    for i in range(len(nodes)):
        for j in range(i + 1, len(nodes)):
            if math.dist(nodes[i], nodes[j]) <= EDGE_MAX and ground.walk(nodes[i], nodes[j]) and ground.walk(nodes[j], nodes[i]):
                edges.append((i, j))
    return {
        "world": "%08X" % master["world"],
        "cell": "%08X" % cell["id"],
        "cell_grid": cell["grid"],
        "start_from": note,
        "start_heading": start[5],
        "coc_markers": [{"ref": "%08X" % c["ref"], "cell": c["cell"].get("edid", ""), "at": [round(v, 2) for v in c["at"]]} for c in master["cocs"]],
        "navmeshes": len(master["meshes"]),
        "triangle_size": master.get("triangle_size"),
        "triangles": len(ground.tris),
        "triangles_reached": len(ground.part),
        "refs": master["refs"],
        "bounds": [round(min(xs)), round(min(ys)), round(max(xs)), round(max(ys))],
        "nodes": [[round(v) for v in p] for p in nodes],
        "edges": [list(e) for e in edges],
    }


def header(table):
    lines = [
        "#pragma once",
        "",
        '#include "MarketWalk.h"',
        "",
        "#include <array>",
        "",
        "// Made by tools/marketwalk.py from the game's master file (Fallout4.esm): do not edit by hand.",
        "// The start: " + table["start_from"] + ", cell DiamondCityOrigin (" + table["cell"] + "). The places and walks lie on the",
        "// navmesh of worldspace " + table["world"] + ": " + str(table["triangles_reached"]) + " of its " + str(table["triangles"]) + " triangles are one ground with the start.",
        "namespace MarketWalk",
        "{",
        "\tinline constexpr std::array<Place, %d> DIAMOND_CITY_PLACES{ {" % len(table["nodes"]),
    ]
    for n in table["nodes"]:
        lines.append("\t\t{ %d.0f, %d.0f, %d.0f }," % tuple(n))
    lines += ["\t} };", "", "\tinline constexpr std::array<Walk, %d> DIAMOND_CITY_WALKS{ {" % len(table["edges"])]
    for at in range(0, len(table["edges"]), 10):
        lines.append("\t\t" + " ".join("{ %d, %d }," % tuple(e) for e in table["edges"][at:at + 10]))
    lines += [
        "\t} };",
        "",
        "\t[[nodiscard]] inline const Table& DiamondCity()",
        "\t{",
        "\t\tstatic const Table table{ 0x%s, %sf, DIAMOND_CITY_PLACES, DIAMOND_CITY_WALKS };" % (table["world"], repr(round(float(table["start_heading"]), 4))),
        "\t\treturn table;",
        "\t}",
        "}",
    ]
    return "\n".join(lines) + "\n"


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    if argv[1] == "--header":
        with open(argv[2], encoding="ascii") as f:
            sys.stdout.write(header(json.load(f)))
        return 0
    table = build(read_master(argv[1]))
    text = json.dumps(table, separators=(",", ":"))
    if "--out" in argv:
        with open(argv[argv.index("--out") + 1], "w", encoding="ascii") as f:
            f.write(text + "\n")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
