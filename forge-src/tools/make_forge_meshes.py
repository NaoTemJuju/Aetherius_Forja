#!/usr/bin/env python3
"""AETHERIUS - FORJA: Gera as 11 meshes 3D (.nif) da bancada de ferraria.

Python puro (sem dependencias externas), usando o layout BSTriShape de Skyrim SE/AE.
Saida: Data/meshes/AetheriusForja/*.nif
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from nif import Nif

MOD_ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT_DIR = os.path.join(MOD_ROOT, "Data", "meshes", "AetheriusForja")
TEX = "textures\\AetheriusForja\\"


def nb(c):
    return max(0, min(255, int(round((c + 1.0) * 127.5))))


def vert(p, uv, n, t, bt):
    return (
        struct.pack("<4f", p[0], p[1], p[2], bt[0])
        + struct.pack("<e", uv[0])
        + struct.pack("<e", uv[1])
        + bytes([nb(n[0]), nb(n[1]), nb(n[2]), nb(bt[1])])
        + bytes([nb(t[0]), nb(t[1]), nb(t[2]), nb(bt[2])])
    )


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return tuple(c / l for c in v)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def mul(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


class Mesh:
    def __init__(self):
        self.V, self.I = [], []

    def v(self, p, uv, n, t=(1, 0, 0)):
        n = norm(n)
        t = sub(t, mul(n, dot(t, n)))
        if dot(t, t) < 1e-12:
            t = cross(n, (0, 0, 1) if abs(n[2]) < 0.9 else (1, 0, 0))
        t = norm(t)
        bt = cross(n, t)
        self.V.append((p, uv, n, t, bt))
        return len(self.V) - 1

    def quad(self, ps, uvs, n=None):
        if n is None:
            n = norm(cross(sub(ps[1], ps[0]), sub(ps[2], ps[0])))
        t = sub(ps[1], ps[0])
        i = [self.v(p, uv, n, t) for p, uv in zip(ps, uvs)]
        self.I += [i[0], i[1], i[2], i[0], i[2], i[3]]

    def box(self, cx, cy, cz, hx, hy, hz, uv_scale=0.12):
        x0, x1 = cx - hx, cx + hx
        y0, y1 = cy - hy, cy + hy
        z0, z1 = cz - hz, cz + hz
        ux, uy, uz = 2 * hx * uv_scale, 2 * hy * uv_scale, 2 * hz * uv_scale
        # topo (+z)
        self.quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], [(0, 0), (ux, 0), (ux, uy), (0, uy)], (0, 0, 1))
        # base (-z)
        self.quad([(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], [(0, 0), (ux, 0), (ux, uy), (0, uy)], (0, 0, -1))
        # frente (-y)
        self.quad([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], [(0, 0), (ux, 0), (ux, uz), (0, uz)], (0, -1, 0))
        # fundo (+y)
        self.quad([(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)], [(0, 0), (ux, 0), (ux, uz), (0, uz)], (0, 1, 0))
        # esquerda (-x)
        self.quad([(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], [(0, 0), (uy, 0), (uy, uz), (0, uz)], (-1, 0, 0))
        # direita (+x)
        self.quad([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], [(0, 0), (uy, 0), (uy, uz), (0, uz)], (1, 0, 0))

    def lathe(self, prof, segs=32, center=(0, 0, 0), urep=1.0, vrep=1.0, axis="z"):
        L = [0.0]
        for k in range(1, len(prof)):
            L.append(L[-1] + math.hypot(prof[k][0] - prof[k - 1][0], prof[k][1] - prof[k - 1][1]))
        tot = L[-1] or 1.0
        rows = []
        for i in range(segs + 1):
            ang = 2.0 * math.pi * i / segs
            ca, sa = math.cos(ang), math.sin(ang)
            row = []
            for k, (r, h) in enumerate(prof):
                k0, k1 = max(0, k - 1), min(len(prof) - 1, k + 1)
                dr, dh = prof[k1][0] - prof[k0][0], prof[k1][1] - prof[k0][1]
                nr, nh = dh, -dr
                if axis == "z":
                    p = (center[0] + r * ca, center[1] + r * sa, center[2] + h)
                    nn = (nr * ca, nr * sa, nh)
                    tt = (-sa, ca, 0)
                else:
                    p = (center[0] + h, center[1] + r * ca, center[2] + r * sa)
                    nn = (nh, nr * ca, nr * sa)
                    tt = (0, -sa, ca)
                if abs(nr) + abs(nh) < 1e-9:
                    nn = (0, 0, 1) if axis == "z" else (1, 0, 0)
                row.append(self.v(p, (i / segs * urep, L[k] / tot * vrep), nn, tt))
            rows.append(row)
        for i in range(segs):
            for k in range(len(prof) - 1):
                a, b, c, d = rows[i][k], rows[i + 1][k], rows[i + 1][k + 1], rows[i][k + 1]
                self.I += [a, c, b, a, d, c]

    def cylinder(self, p0, p1, r, segs=18, caps=True, r1=None):
        if r1 is None:
            r1 = r
        d = sub(p1, p0)
        L = math.sqrt(dot(d, d))
        if L < 1e-9:
            return
        ax = mul(d, 1.0 / L)
        a = norm(cross(ax, (0, 0, 1) if abs(ax[2]) < 0.9 else (1, 0, 0)))
        b = cross(ax, a)
        base = len(self.V)
        for i in range(segs + 1):
            th = 2.0 * math.pi * i / segs
            dirv = add(mul(a, math.cos(th)), mul(b, math.sin(th)))
            self.v(add(p0, mul(dirv, r)), (0.0, i / segs), dirv, ax)
            self.v(add(p1, mul(dirv, r1)), (1.0, i / segs), dirv, ax)
        for i in range(segs):
            q0, q1, q2, q3 = base + 2 * i, base + 2 * i + 1, base + 2 * i + 3, base + 2 * i + 2
            self.I += [q0, q2, q1, q0, q3, q2]
        if caps:
            for k, (p, rr, nn) in enumerate(((p0, r, mul(ax, -1)), (p1, r1, ax))):
                if rr <= 1e-6:
                    continue
                c = self.v(p, (0.5, 0.5), nn, a)
                ring = []
                for i in range(segs + 1):
                    th = 2.0 * math.pi * i / segs
                    dirv = add(mul(a, math.cos(th)), mul(b, math.sin(th)))
                    ring.append(self.v(add(p, mul(dirv, rr)), (0.5 + 0.5 * math.cos(th), 0.5 + 0.5 * math.sin(th)), nn, a))
                for i in range(segs):
                    if k == 0:
                        self.I += [c, ring[i + 1], ring[i]]
                    else:
                        self.I += [c, ring[i], ring[i + 1]]

    def sphere(self, center, rx, ry, rz, rings=8, segs=14):
        rows = []
        for r_i in range(rings + 1):
            phi = math.pi * r_i / rings - math.pi * 0.5
            cp, sp = math.cos(phi), math.sin(phi)
            row = []
            for s_i in range(segs + 1):
                th = 2.0 * math.pi * s_i / segs
                ct, st = math.cos(th), math.sin(th)
                p = (center[0] + rx * cp * ct, center[1] + ry * cp * st, center[2] + rz * sp)
                nn = norm((cp * ct / max(rx, 1e-4), cp * st / max(ry, 1e-4), sp / max(rz, 1e-4)))
                tt = (-st, ct, 0.0)
                row.append(self.v(p, (s_i / segs, r_i / rings), nn, tt))
            rows.append(row)
        for r_i in range(rings):
            for s_i in range(segs):
                a, b, c, d = rows[r_i][s_i], rows[r_i + 1][s_i], rows[r_i + 1][s_i + 1], rows[r_i][s_i + 1]
                self.I += [a, b, c, a, c, d]

    def loft(self, rings_pts, closed_u=True, cap_start=True, cap_end=True, uv_scale=0.14):
        """Extrusao organica suave entre multiplos aneis poligonais (laminas em losango, arcos, curvas)."""
        if len(rings_pts) < 2:
            return
        n_ring = len(rings_pts[0])
        if n_ring < 3:
            return
        # Calcula comprimento acumulado ao longo dos aneis para UV limpo
        centers = []
        for rp in rings_pts:
            cx = sum(p[0] for p in rp) / n_ring
            cy = sum(p[1] for p in rp) / n_ring
            cz = sum(p[2] for p in rp) / n_ring
            centers.append((cx, cy, cz))
        vs = [0.0]
        for k in range(1, len(centers)):
            d = sub(centers[k], centers[k - 1])
            vs.append(vs[-1] + math.sqrt(dot(d, d)))

        m_seg = n_ring if closed_u else (n_ring - 1)
        for k in range(len(rings_pts) - 1):
            r0, r1 = rings_pts[k], rings_pts[k + 1]
            v0, v1 = vs[k] * uv_scale, vs[k + 1] * uv_scale
            for i in range(m_seg):
                j = (i + 1) % n_ring
                p00, p01, p11, p10 = r0[i], r0[j], r1[j], r1[i]
                # Normal da face (ou suave)
                e1 = sub(p01, p00)
                e2 = sub(p10, p00)
                n = cross(e1, e2)
                if dot(n, n) < 1e-10:
                    e1 = sub(p11, p01)
                    e2 = sub(p10, p01)
                    n = cross(e1, e2)
                if dot(n, n) < 1e-10:
                    continue
                n = norm(n)
                u0 = (i / n_ring)
                u1 = ((i + 1) / n_ring)
                self.quad([p00, p01, p11, p10], [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], n)

        if cap_start:
            rp = rings_pts[0]
            c = centers[0]
            e1 = sub(rp[1], c)
            e2 = sub(rp[0], c)
            n = norm(cross(e1, e2))
            ci = self.v(c, (0.5, 0.5), n)
            idxs = [self.v(p, (0.5, 0.5), n) for p in rp]
            for i in range(n_ring):
                j = (i + 1) % n_ring
                self.I += [ci, idxs[j], idxs[i]]
        if cap_end:
            rp = rings_pts[-1]
            c = centers[-1]
            e1 = sub(rp[0], c)
            e2 = sub(rp[1], c)
            n = norm(cross(e1, e2))
            ci = self.v(c, (0.5, 0.5), n)
            idxs = [self.v(p, (0.5, 0.5), n) for p in rp]
            for i in range(n_ring):
                j = (i + 1) % n_ring
                self.I += [ci, idxs[i], idxs[j]]

    def bounds(self):
        ps = [v[0] for v in self.V]
        c = tuple((min(p[k] for p in ps) + max(p[k] for p in ps)) / 2.0 for k in range(3))
        r = max(math.sqrt(sum((p[k] - c[k]) ** 2 for k in range(3))) for p in ps)
        return c, r

    def data(self):
        return b"".join(vert(*v) for v in self.V), self.I


def shader_block(template, texset_ref, spec, gloss):
    b = bytearray(template)
    struct.pack_into("<I", b, 0, 0)
    sf1, sf2 = struct.unpack_from("<II", b, 16)
    struct.pack_into("<II", b, 16, sf1 & ~0x80, sf2 & ~0x8000)
    struct.pack_into("<i", b, 40, texset_ref)
    struct.pack_into("<f", b, 72, float(gloss))
    struct.pack_into("<3f", b, 76, 1.0, 1.0, 1.0)
    struct.pack_into("<f", b, 88, float(spec))
    return bytes(b[:100])


def texset_block(paths):
    paths = list(paths) + [""] * (9 - len(paths))
    return struct.pack("<I", 9) + b"".join(struct.pack("<I", len(p)) + p.encode() for p in paths)


def write_nif(name, shapes):
    n = Nif(open(os.path.join(HERE, "template.nif"), "rb").read())
    shape_t, shader_t = n.blocks[6], n.blocks[7]
    n.shorts = [b"AetheriusForja\x00", b"\x00", b"make_forge_meshes.py\x00"]
    n.strings = ["AetheriusForja" + name, "INV", "BSX"] + [s[0] for s in shapes]
    n.types = ["BSFadeNode", "BSInvMarker", "BSXFlags", "BSTriShape", "BSLightingShaderProperty", "BSShaderTextureSet"]
    blocks, tidx = [], []
    child_refs = [3 + 3 * i for i in range(len(shapes))]
    root = (
        struct.pack("<iI2i", 0, 2, 1, 2)
        + struct.pack("<iI", -1, 0x0E)
        + struct.pack("<3f", 0, 0, 0)
        + struct.pack("<9f", 1, 0, 0, 0, 1, 0, 0, 0, 1)
        + struct.pack("<f", 1.0)
        + struct.pack("<i", -1)
        + struct.pack("<I", len(shapes))
        + b"".join(struct.pack("<i", r) for r in child_refs)
        + struct.pack("<I", 0)
    )
    blocks += [root, struct.pack("<i3Hf", 1, 0, 0, 0, 1.0), struct.pack("<iI", 2, 0)]
    tidx += [0, 1, 2]
    for k, (sname, mesh, tex, (spec, gloss)) in enumerate(shapes):
        me = 3 + 3 * k
        head = bytearray(shape_t[:108])
        struct.pack_into("<i", head, 0, 3 + k)
        struct.pack_into("<I", head, 12, 0x0E)
        struct.pack_into("<3f9ff", head, 16, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1.0)
        struct.pack_into("<i", head, 68, -1)
        c, r = mesh.bounds()
        struct.pack_into("<4f", head, 72, c[0], c[1], c[2], r)
        struct.pack_into("<iii", head, 88, -1, me + 1, -1)
        verts, idx = mesh.data()
        assert len(mesh.V) < 65536, f"{sname}: vertices demais ({len(mesh.V)})"
        data = verts + struct.pack(f"<{len(idx)}H", *idx)
        shape = bytes(head) + struct.pack("<HHI", len(idx) // 3, len(mesh.V), len(data)) + data + struct.pack("<I", 0)
        path = tex if "\\" in tex else TEX + tex
        blocks += [shape, shader_block(shader_t, me + 2, spec, gloss), texset_block([path + ".dds", path + "_n.dds"])]
        tidx += [3, 4, 5]
    n.blocks = [bytearray(b) for b in blocks]
    n.tidx = tidx
    n.groups = []
    n.footer = struct.pack("<II", 1, 0)
    out = os.path.join(OUT_DIR, name + ".nif")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "wb").write(n.write())
    print(f"wrote {name}.nif ({sum(len(s[1].V) for s in shapes)} verts)")


IRON_S = (1.35, 64)
STEEL_S = (1.65, 82)
BRASS_S = (1.5, 76)
STONE_S = (0.28, 16)
WOOD_S = (0.35, 22)
LEATHER_S = (0.42, 26)
SOOT_S = (0.12, 8)
WATER_S = (3.6, 160)


def build_all():
    # 1. ForgeTable.nif — Mesa central rustica de pranchas de madeira escura SEM PES (topo z=0)
    # Cobertura: X in [-78, +78], Y in [-36, +34] — exatamente a mesa frontal de moldes/ferramentas
    planks = Mesh()
    plank_w = 78.0
    plank_d = 11.2
    gap = 0.55
    for idx in range(6):
        yc = -30.0 + idx * (plank_d + gap)
        extra_x = ((idx * 5) % 3 - 1) * 1.8
        planks.box(0.0, yc, -4.5, plank_w + extra_x, plank_d * 0.5, 4.5, uv_scale=0.025)
    # Duas travessas grossas sob o tampo (sem pes visiveis)
    frame = Mesh()
    frame.box(-56.0, -1.0, -10.5, 6.5, 34.0, 2.2, uv_scale=0.03)
    frame.box(56.0, -1.0, -10.5, 6.5, 34.0, 2.2, uv_scale=0.03)
    write_nif("ForgeTable", [("Planks", planks, "wood", WOOD_S), ("Frame", frame, "wood", WOOD_S)])

    # 2. ForgeHearth.nif — Fornalha de pedra com parede traseira alta e bacia de brasa
    stone = Mesh()
    stone.lathe([
        (10.8, 0.0), (10.5, 4.4), (9.8, 4.8), (8.2, 4.8), (7.6, 2.2), (0.01, 2.2)
    ], segs=28, urep=3.0, vrep=1.0)
    # Parede protetora traseira (+y)
    stone.box(0.0, 8.6, 6.2, 9.4, 2.2, 6.2, uv_scale=0.09)
    grate = Mesh()
    for gx in (-5.0, -2.5, 0.0, 2.5, 5.0):
        grate.box(gx, 0.0, 2.7, 0.28, 6.8, 0.22)
    write_nif("ForgeHearth", [("HearthStone", stone, "granite", STONE_S), ("Grate", grate, "iron", IRON_S)])

    # 3. ForgeCoals.nif — Cama de brasas com caroços irregulares
    coals = Mesh()
    coals.sphere((0.0, 0.0, -0.3), 7.4, 7.0, 1.6, rings=7, segs=18)
    for k in range(18):
        ang = k * 2.39996
        rad = 1.4 + (k % 5) * 1.15
        cx = math.cos(ang) * rad
        cy = math.sin(ang) * rad * 0.9
        cz = 0.45 + 0.55 * math.cos(k * 1.7)
        coals.sphere((cx, cy, cz), 1.3 + (k % 3) * 0.25, 1.1 + (k % 2) * 0.3, 0.75, rings=5, segs=9)
    write_nif("ForgeCoals", [("Coals", coals, "soot", SOOT_S)])

    # 4. ForgeBellows.nif — Fole de couro sanfonado com tábuas e bocal de latão
    wood = Mesh()
    wood.box(-1.5, 0.0, 0.35, 5.8, 3.8, 0.35)
    wood.box(-1.5, 0.0, 3.65, 5.8, 3.8, 0.35)
    wood.box(-8.5, 0.0, 0.35, 2.2, 0.65, 0.30)
    wood.box(-8.5, 0.0, 3.65, 2.2, 0.65, 0.30)
    bag = Mesh()
    bag.box(-1.5, 0.0, 2.0, 5.1, 3.3, 1.35)
    nozzle = Mesh()
    nozzle.cylinder((4.2, 0.0, 2.0), (8.6, 0.0, 1.5), 1.1, segs=16, r1=0.55)
    write_nif("ForgeBellows", [
        ("Boards", wood, "wood", WOOD_S),
        ("Leather", bag, "leather", LEATHER_S),
        ("Nozzle", nozzle, "brass", BRASS_S),
    ])

    # 5. ForgeStump.nif — Cepo de madeira com aros de ferro (topo em z=4.2)
    stump = Mesh()
    stump.cylinder((0.0, 0.0, 0.0), (0.0, 0.0, 4.2), 6.2, segs=22, r1=5.9)
    bands = Mesh()
    bands.cylinder((0.0, 0.0, 0.8), (0.0, 0.0, 1.35), 6.22, segs=22, caps=False, r1=6.18)
    bands.cylinder((0.0, 0.0, 3.1), (0.0, 0.0, 3.65), 6.06, segs=22, caps=False, r1=6.02)
    write_nif("ForgeStump", [("Log", stump, "wood", WOOD_S), ("Bands", bands, "iron", IRON_S)])

    # 6. ForgeAnvil.nif — Bigorna clássica (base em z=0, face de trabalho em z=3.2 => world z=7.4)
    anvil = Mesh()
    anvil.box(0.0, 0.0, 0.45, 5.4, 3.2, 0.45)       # pé
    anvil.box(0.0, 0.0, 1.45, 3.6, 2.0, 0.65)       # cintura
    anvil.box(-0.6, 0.0, 2.65, 6.2, 2.45, 0.58)     # corpo + face plana (topo z=3.23)
    # Chifre cônico à direita (+x)
    anvil.cylinder((5.4, 0.0, 2.75), (10.6, 0.0, 2.85), 1.55, segs=18, r1=0.22)
    # Cauda/calcanhar à esquerda (-x)
    anvil.box(-7.5, 0.0, 2.80, 1.5, 1.9, 0.40)
    write_nif("ForgeAnvil", [("Anvil", anvil, "iron", IRON_S)])

    # 7. ForgeWorkpiece.nif — Barra/lâmina em forjamento (centro em z=0, comprimento ~10.8)
    bar = Mesh()
    bar.box(0.0, 0.0, 0.0, 5.2, 1.15, 0.42)
    bar.box(5.7, 0.0, 0.0, 0.7, 0.75, 0.30)
    bar.box(-5.7, 0.0, 0.0, 0.7, 0.75, 0.30)
    write_nif("ForgeWorkpiece", [("Workpiece", bar, "iron", STEEL_S)])

    # 8. ForgeHammer.nif — Martelo de ferreiro (cabeça na origem, cabo estendendo para -y)
    head = Mesh()
    head.box(0.0, 0.0, 0.0, 2.4, 1.15, 1.15)
    head.cylinder((2.2, 0.0, 0.0), (3.1, 0.0, 0.0), 1.05, segs=14, r1=0.65)
    handle = Mesh()
    handle.cylinder((0.0, -0.5, 0.0), (0.0, -10.5, 0.0), 0.45, segs=14, r1=0.58)
    write_nif("ForgeHammer", [("Head", head, "iron", IRON_S), ("Handle", handle, "wood", WOOD_S)])

    # 9. ForgeTongs.nif — Tenaz de ferreiro (pinça em +y, cabos em -y)
    tongs = Mesh()
    tongs.cylinder((-0.6, -7.5, 0.0), (-0.25, 0.2, 0.0), 0.22, segs=10)
    tongs.cylinder((0.6, -7.5, 0.0), (0.25, 0.2, 0.0), 0.22, segs=10)
    tongs.box(0.0, 0.4, 0.0, 0.65, 0.55, 0.32)
    tongs.cylinder((-0.35, 0.6, 0.0), (-0.55, 3.8, 0.0), 0.24, segs=10, r1=0.18)
    tongs.cylinder((0.35, 0.6, 0.0), (0.55, 3.8, 0.0), 0.24, segs=10, r1=0.18)
    write_nif("ForgeTongs", [("Tongs", tongs, "iron", IRON_S)])

    # 10. ForgeQuenchTub.nif — Tina de madeira com aros de ferro (topo z=8.4)
    tub = Mesh()
    tub.lathe([
        (5.6, 0.0), (6.3, 8.4), (5.7, 8.4), (5.1, 1.0), (0.01, 1.0)
    ], segs=28, urep=4.0, vrep=1.0)
    hoops = Mesh()
    hoops.cylinder((0.0, 0.0, 1.6), (0.0, 0.0, 2.3), 5.82, segs=28, caps=False, r1=5.88)
    hoops.cylinder((0.0, 0.0, 6.2), (0.0, 0.0, 6.9), 6.20, segs=28, caps=False, r1=6.26)
    write_nif("ForgeQuenchTub", [("Staves", tub, "wood", WOOD_S), ("Hoops", hoops, "iron", IRON_S)])

    # 11. ForgeQuenchWater.nif — Superficie de agua realista com multiplos aneis concentricos, leve menisco e textura real do Skyrim
    water = Mesh()
    segs = 36
    rings_r = [0.0, 1.3, 2.7, 4.1, 5.15, 5.55]
    rings_z = [0.0, 0.03, -0.02, 0.04, 0.09, 0.16]
    grid = []
    for rk, (rr, zz) in enumerate(zip(rings_r, rings_z)):
        row = []
        for s in range(segs + 1):
            ang = 2.0 * math.pi * s / segs
            ca, sa = math.cos(ang), math.sin(ang)
            px, py = rr * ca, rr * sa
            # Leve inclinacao da normal para reflexo liquido rico
            nx = -ca * (0.04 if rk < 4 else 0.14)
            ny = -sa * (0.04 if rk < 4 else 0.14)
            u = 0.5 + (px / 11.1) * 1.4
            v = 0.5 + (py / 11.1) * 1.4
            row.append(water.v((px, py, zz), (u, v), (nx, ny, 1.0), (1, 0, 0)))
        grid.append(row)
    for rk in range(len(rings_r) - 1):
        for s in range(segs):
            a, b, c, d = grid[rk][s], grid[rk + 1][s], grid[rk + 1][s + 1], grid[rk][s + 1]
            water.I += [a, b, c, a, c, d]
    write_nif("ForgeQuenchWater", [("Water", water, "textures\\puddle\\decalpuddles", WATER_S)])

    # 12. ForgeMoldRack.nif — Estante de Molde vertical com textura real de madeira do Skyrim/Skyland (topo z=28, base z=0)
    rack_wood = Mesh()
    # Base, topo e fundo em tabuas verticais
    rack_wood.box(0.0, 0.0, 1.0, 22.0, 5.5, 1.0, uv_scale=0.045)
    rack_wood.box(0.0, 0.0, 27.0, 22.5, 5.8, 1.0, uv_scale=0.045)
    for px in (-18.0, -10.8, -3.6, 3.6, 10.8, 18.0):
        rack_wood.box(px, 4.6, 14.0, 3.3, 0.9, 12.2, uv_scale=0.045)
    # Divisorias verticais dos compartimentos de moldes (5 baias)
    for dx in (-21.0, -12.6, -4.2, 4.2, 12.6, 21.0):
        rack_wood.box(dx, -0.2, 14.0, 0.85, 5.0, 12.2, uv_scale=0.045)
    rack_iron = Mesh()
    rack_iron.box(-21.2, -5.0, 14.0, 0.9, 0.4, 12.8, uv_scale=0.1)
    rack_iron.box(21.2, -5.0, 14.0, 0.9, 0.4, 12.8, uv_scale=0.1)
    rack_iron.box(0.0, -5.0, 1.2, 22.0, 0.45, 0.7, uv_scale=0.1)
    write_nif("ForgeMoldRack", [
        ("RackWood", rack_wood, "textures\\architecture\\whiterun\\wrwoodplanks01", WOOD_S),
        ("RackIron", rack_iron, "iron", IRON_S),
    ])

    # 13. ForgeMoldBlade.nif — Molde de Lamina (bloco de pedra/ferro com sulco alongado de espada)
    mb_stone = Mesh()
    mb_stone.box(0.0, 0.0, 0.7, 5.6, 12.5, 0.7, uv_scale=0.09)      # base
    mb_stone.box(-3.8, 0.0, 2.0, 1.8, 12.5, 0.75, uv_scale=0.09)    # borda esquerda
    mb_stone.box(3.8, 0.0, 2.0, 1.8, 12.5, 0.75, uv_scale=0.09)     # borda direita
    mb_stone.box(0.0, 11.0, 2.0, 3.8, 1.5, 0.75, uv_scale=0.09)     # topo (ponta)
    mb_stone.box(0.0, -11.0, 2.0, 3.8, 1.5, 0.75, uv_scale=0.09)    # base (cabo)
    # Relevo interno de guarda/espiga
    mb_cavity = Mesh()
    mb_cavity.box(0.0, 1.2, 1.45, 1.3, 8.2, 0.12, uv_scale=0.12)
    mb_cavity.box(0.0, -5.8, 1.45, 3.0, 0.75, 0.12, uv_scale=0.12)
    mb_cavity.box(0.0, -8.2, 1.45, 0.65, 2.0, 0.12, uv_scale=0.12)
    write_nif("ForgeMoldBlade", [("MoldBody", mb_stone, "granite", STONE_S), ("BladeCavity", mb_cavity, "soot", SOOT_S)])

    # Texturas reais 2K/4K do Skyrim / Skyland AIO (ferro plano continuo sem tracos de atlas, couro real, terra, pedra, madeira)
    SKY_WOOD  = "textures\\architecture\\whiterun\\wrwoodplanks01"
    SKY_IRON  = "textures\\architecture\\windhelm\\whflatiron1"
    SKY_STONE = "textures\\clutter\\blacksmith\\blacksmithstone01"
    SKY_DIRT  = "textures\\architecture\\whiterun\\wrbasedirt01"
    SKY_MUD   = "textures\\architecture\\windhelm\\whroughgroundmud"

    # Helpers SDF e malha esculpida (heightfield) em Python puro para os 3 moldes de alta fidelidade
    def _clamp(v, a, b):
        return a if v < a else (b if v > b else v)

    def _smoothstep(e0, e1, x):
        t = _clamp((x - e0) / (e1 - e0 + 1e-12), 0.0, 1.0)
        return t * t * (3.0 - 2.0 * t)

    def _smin(a, b, k):
        h = _clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
        return b * (1.0 - h) + a * h - k * h * (1.0 - h)

    def _sd_box(px, py, cx, cy, hx, hy, r=0.0):
        dx = abs(px - cx) - (hx - r)
        dy = abs(py - cy) - (hy - r)
        return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r

    def _sd_circle(px, py, cx, cy, r):
        return math.hypot(px - cx, py - cy) - r

    def _sd_capsule(px, py, ax, ay, bx, by, r):
        pax, pay = px - ax, py - ay
        bax, bay = bx - ax, by - ay
        h = _clamp((pax * bax + pay * bay) / (bax * bax + bay * bay + 1e-12), 0.0, 1.0)
        return math.hypot(pax - bax * h, pay - bay * h) - r

    def _sd_trapezoid(px, py, cx, cy, w_bot, w_top, h, r=0.0):
        qx = abs(px - cx)
        qy = py - cy
        hh = h * 0.5
        t = _clamp((qy + hh) / (h + 1e-12), 0.0, 1.0)
        hw = w_bot * (1.0 - t) + w_top * t
        dx = qx - (hw - r)
        dy = abs(qy) - (hh - r)
        return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r

    def _chip_noise(x, y):
        return (
            math.sin(x * 0.71 + y * 0.43) * 0.35
            + math.cos(x * 1.43 - y * 1.17) * 0.25
            + math.sin(x * 2.79 + y * 2.37 + 1.2) * 0.16
            + math.cos(x * 4.83 - y * 3.69 + 0.5) * 0.09
        )

    def build_rect_slab_split(nx, ny, hx, hy, top_z, depth_fn, uv_scale=0.068, corner_r=0.95, cav_thresh=0.28):
        """Gera dois BSTriShapes complementares e estanques (bloco externo chanfrado + cavidade escavada)."""
        xs = [-hx + (2.0 * hx * i) / (nx - 1) for i in range(nx)]
        ys = [-hy + (2.0 * hy * j) / (ny - 1) for j in range(ny)]
        Z = [[0.0] * nx for _ in range(ny)]
        D = [[0.0] * nx for _ in range(ny)]
        for j, y in enumerate(ys):
            for i, x in enumerate(xs):
                bev = _smoothstep(0.0, -0.82, _sd_box(x, y, 0.0, 0.0, hx, hy, corner_r))
                dep = depth_fn(x, y)
                D[j][i] = dep
                Z[j][i] = _clamp(top_z - dep - (1.0 - bev) * 0.68 + 0.045 * _chip_noise(x * 0.85, y * 0.85) * bev, 0.45, top_z + 0.25)

        dx = (2.0 * hx) / (nx - 1)
        dy = (2.0 * hy) / (ny - 1)
        outer, cav = Mesh(), Mesh()
        map_o = [[-1] * nx for _ in range(ny)]
        map_c = [[-1] * nx for _ in range(ny)]

        def get_v(i, j, target, vmap):
            if vmap[j][i] >= 0:
                return vmap[j][i]
            i0, i1 = max(0, i - 1), min(nx - 1, i + 1)
            j0, j1 = max(0, j - 1), min(ny - 1, j + 1)
            dzdx = (Z[j][i1] - Z[j][i0]) / ((i1 - i0) * dx)
            dzdy = (Z[j1][i] - Z[j0][i]) / ((j1 - j0) * dy)
            idx_v = target.v((xs[i], ys[j], Z[j][i]), ((xs[i] + hx) * uv_scale, (ys[j] + hy) * uv_scale), (-dzdx, -dzdy, 1.0), (1.0, 0.0, 0.0))
            vmap[j][i] = idx_v
            return idx_v

        for j in range(ny - 1):
            for i in range(nx - 1):
                for (i0, j0), (i1, j1), (i2, j2) in (
                    ((i, j), (i + 1, j), (i + 1, j + 1)),
                    ((i, j), (i + 1, j + 1), (i, j + 1)),
                ):
                    avg_d = (D[j0][i0] + D[j1][i1] + D[j2][i2]) / 3.0
                    if avg_d > cav_thresh:
                        cav.I += [get_v(i0, j0, cav, map_c), get_v(i1, j1, cav, map_c), get_v(i2, j2, cav, map_c)]
                    else:
                        outer.I += [get_v(i0, j0, outer, map_o), get_v(i1, j1, outer, map_o), get_v(i2, j2, outer, map_o)]

        def add_skirt(pts, out_n):
            acc = 0.0
            for k in range(len(pts) - 1):
                x0, y0, z0 = pts[k]
                x1, y1, z1 = pts[k + 1]
                seg = math.hypot(x1 - x0, y1 - y0)
                u0, u1 = acc * uv_scale, (acc + seg) * uv_scale
                acc += seg
                outer.quad(
                    [(x0, y0, 0.0), (x1, y1, 0.0), (x1, y1, z1), (x0, y0, z0)],
                    [(u0, 0.0), (u1, 0.0), (u1, z1 * uv_scale), (u0, z0 * uv_scale)],
                    out_n,
                )

        add_skirt([(xs[i], ys[0], Z[0][i]) for i in range(nx)], (0, -1, 0))
        add_skirt([(xs[-1], ys[j], Z[j][-1]) for j in range(ny)], (1, 0, 0))
        add_skirt([(xs[i], ys[-1], Z[-1][i]) for i in range(nx - 1, -1, -1)], (0, 1, 0))
        add_skirt([(xs[0], ys[j], Z[j][0]) for j in range(ny - 1, -1, -1)], (-1, 0, 0))
        outer.quad([(-hx, hy, 0.0), (hx, hy, 0.0), (hx, -hy, 0.0), (-hx, -hy, 0.0)], [(0, 0), (1, 0), (1, 1), (0, 1)], (0, 0, -1))
        return outer, cav

    def build_polar_slab_split(nr, nt, radius, top_z, depth_fn, uv_scale=0.068, cav_thresh=0.28):
        """Gera bloco circular talhado + cavidade concava estanque (para Molde de Escudo)."""
        X = [[0.0] * nr for _ in range(nt)]
        Y = [[0.0] * nr for _ in range(nt)]
        Z = [[0.0] * nr for _ in range(nt)]
        D = [[0.0] * nr for _ in range(nt)]

        def eval_z(x, y):
            rr = math.hypot(x, y)
            bv = _smoothstep(radius, radius - 0.88, rr)
            return _clamp(top_z - depth_fn(x, y, rr) - (1.0 - bv) * 0.62 + 0.045 * _chip_noise(x * 0.8, y * 0.8) * bv, 0.45, top_z + 0.25)

        for t in range(nt):
            th = (2.0 * math.pi * t) / nt
            rim_v = 1.0 + 0.010 * math.sin(th * 7.0 + 0.4) + 0.007 * math.cos(th * 11.0 - 0.7)
            ct, st = math.cos(th), math.sin(th)
            for r in range(nr):
                R = (radius * r) / (nr - 1)
                x, y = R * rim_v * ct, R * rim_v * st
                X[t][r], Y[t][r] = x, y
                D[t][r] = depth_fn(x, y, R)
                bv = _smoothstep(radius, radius - 0.88, R)
                Z[t][r] = _clamp(top_z - D[t][r] - (1.0 - bv) * 0.62 + 0.045 * _chip_noise(x * 0.8, y * 0.8) * bv, 0.45, top_z + 0.25)

        outer, cav = Mesh(), Mesh()
        map_o = [[-1] * nr for _ in range(nt)]
        map_c = [[-1] * nr for _ in range(nt)]
        eps = 0.14

        def get_v(t, r, target, vmap):
            if vmap[t][r] >= 0:
                return vmap[t][r]
            x, y, z = X[t][r], Y[t][r], Z[t][r]
            dzdx = (eval_z(x + eps, y) - eval_z(x - eps, y)) / (2.0 * eps)
            dzdy = (eval_z(x, y + eps) - eval_z(x, y - eps)) / (2.0 * eps)
            idx_v = target.v((x, y, z), ((x + radius) * uv_scale, (y + radius) * uv_scale), (-dzdx, -dzdy, 1.0), (1.0, 0.0, 0.0))
            vmap[t][r] = idx_v
            return idx_v

        for t in range(nt):
            tn = (t + 1) % nt
            for r in range(nr - 1):
                tris = [((t, r), (t, r + 1), (tn, r + 1))] if r == 0 else [((t, r), (t, r + 1), (tn, r + 1)), ((t, r), (tn, r + 1), (tn, r))]
                for (t0, r0), (t1, r1), (t2, r2) in tris:
                    avg_d = (D[t0][r0] + D[t1][r1] + D[t2][r2]) / 3.0
                    if avg_d > cav_thresh:
                        cav.I += [get_v(t0, r0, cav, map_c), get_v(t1, r1, cav, map_c), get_v(t2, r2, cav, map_c)]
                    else:
                        outer.I += [get_v(t0, r0, outer, map_o), get_v(t1, r1, outer, map_o), get_v(t2, r2, outer, map_o)]

        for t in range(nt):
            tn = (t + 1) % nt
            x0, y0, z0 = X[t][-1], Y[t][-1], Z[t][-1]
            x1, y1, z1 = X[tn][-1], Y[tn][-1], Z[tn][-1]
            ang = (2.0 * math.pi * (t + 0.5)) / nt
            u0 = (t / nt) * 2.0 * math.pi * radius * uv_scale
            u1 = ((t + 1) / nt) * 2.0 * math.pi * radius * uv_scale
            outer.quad(
                [(x0, y0, 0.0), (x1, y1, 0.0), (x1, y1, z1), (x0, y0, z0)],
                [(u0, 0.0), (u1, 0.0), (u1, z1 * uv_scale), (u0, z0 * uv_scale)],
                (math.cos(ang), math.sin(ang), 0.0),
            )
        # Base inferior circular (z=0)
        cb = outer.v((0.0, 0.0, 0.0), (0.5, 0.5), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))
        ring_b = [outer.v((X[t][-1], Y[t][-1], 0.0), (0.5 + 0.5 * math.cos(2.0 * math.pi * t / nt), 0.5 + 0.5 * math.sin(2.0 * math.pi * t / nt)), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0)) for t in range(nt)]
        for t in range(nt):
            outer.I += [cb, ring_b[(t + 1) % nt], ring_b[t]]
        return outer, cav

    def build_molten_grid(nx, ny, hx, hy, mask_z_fn, z_level, uv_scale=0.10):
        m = Mesh()
        vid = [[-1] * nx for _ in range(ny)]
        for j in range(ny):
            y = -hy + (2.0 * hy * j) / (ny - 1)
            for i in range(nx):
                x = -hx + (2.0 * hx * i) / (nx - 1)
                ok, zs = mask_z_fn(x, y, z_level)
                if ok:
                    vid[j][i] = m.v((x, y, zs), (x * uv_scale, y * uv_scale), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
        for j in range(ny - 1):
            for i in range(nx - 1):
                a, b, c, d = vid[j][i], vid[j][i + 1], vid[j + 1][i + 1], vid[j + 1][i]
                if a >= 0 and b >= 0 and c >= 0:
                    m.I += [a, b, c]
                if a >= 0 and c >= 0 and d >= 0:
                    m.I += [a, c, d]
        return m

    def add_forged_handle(mesh, x_side, y_center, z_base, sign_x, span_y=2.6, out_x=1.65):
        """Alca de ferro forjado curvada em arco (para blocos/caixas de fundicao medievais)."""
        pts = [
            (x_side - sign_x * 0.25, y_center - span_y, z_base),
            (x_side + sign_x * out_x * 0.85, y_center - span_y * 0.88, z_base + 0.15),
            (x_side + sign_x * out_x, y_center - span_y * 0.52, z_base + 0.38),
            (x_side + sign_x * out_x, y_center + span_y * 0.52, z_base + 0.38),
            (x_side + sign_x * out_x * 0.85, y_center + span_y * 0.88, z_base + 0.15),
            (x_side - sign_x * 0.25, y_center + span_y, z_base),
        ]
        for a, b in zip(pts, pts[1:]):
            mesh.cylinder(a, b, 0.36, segs=8)
        for a in pts[1:-1]:
            mesh.sphere(a, 0.37, 0.37, 0.37, rings=4, segs=8)

    # 13b. ForgeMoldShelf.nif — Estante/Prateleira rustica de moldes logo atras da bancada (topo z=+16.5, base z=-52.0)
    sh_wood = Mesh()
    sh_iron = Mesh()
    # Prancha principal grossa (126 x 22u, topo em z=+16.5)
    sh_wood.box(0.0, 0.0, 14.8, 63.0, 11.0, 1.7, uv_scale=0.025)
    # Batente frontal para os moldes nao escorregarem
    sh_wood.box(0.0, -9.8, 17.1, 62.5, 1.1, 0.9, uv_scale=0.035)
    # Prateleira inferior estrutural
    sh_wood.box(0.0, 1.0, -20.0, 58.0, 9.2, 1.3, uv_scale=0.025)
    # 3 Montantes traseiros robustos + 2 pernas dianteiras + travessas + maos-francesas inclinadas
    for px in (-55.0, 0.0, 55.0):
        sh_wood.box(px, 8.2, -4.0, 2.8, 2.8, 48.0, uv_scale=0.028)
        if px != 0.0:
            sh_wood.box(px, -7.8, -19.4, 2.6, 2.6, 32.6, uv_scale=0.028)
            sh_wood.box(px, 0.2, 9.0, 2.0, 8.8, 2.2, uv_scale=0.03)
            sh_wood.box(px, 0.2, -20.0, 2.0, 8.8, 2.0, uv_scale=0.03)
        sh_wood.cylinder((px, 6.2, -5.0), (px, -7.8, 13.2), 2.1, segs=6, r1=2.1)
    # Espaldar inclinado atras dos 3 moldes (~17 graus para tras)
    for rz, ry in ((24.0, 9.2), (33.0, 12.0), (41.5, 14.6)):
        sh_wood.box(0.0, ry, rz, 61.5, 1.35, 3.7, uv_scale=0.025)
    # Divisorias baixas entre as 3 baias (Ferramentas | Armadura | Escudo)
    for dx in (-20.0, 19.5):
        sh_wood.box(dx, -0.5, 17.6, 1.15, 8.8, 1.25, uv_scale=0.04)
    # Ferragens em ferro batido na borda frontal
    for px in (-55.0, 55.0):
        sh_iron.box(px, -11.1, 14.8, 3.1, 0.45, 2.0, uv_scale=0.08)
        sh_iron.sphere((px - 1.4, -11.6, 14.8), 0.45, 0.35, 0.45, rings=4, segs=8)
        sh_iron.sphere((px + 1.4, -11.6, 14.8), 0.45, 0.35, 0.45, rings=4, segs=8)
    sh_iron.box(0.0, -11.1, 14.8, 3.0, 0.45, 2.0, uv_scale=0.08)
    sh_iron.sphere((0.0, -11.6, 14.8), 0.48, 0.36, 0.48, rings=4, segs=8)
    write_nif("ForgeMoldShelf", [
        ("ShelfWood", sh_wood, SKY_WOOD, WOOD_S),
        ("ShelfIron", sh_iron, SKY_IRON, IRON_S),
    ])

    def kit_cavity_depth(x, y):
        d_sprue = _sd_circle(x, y, 0.0, 5.15, 1.38)
        d_run = min(
            d_sprue,
            _sd_capsule(x, y, 0.0, 4.7, 0.0, 2.75, 0.44),
            _sd_capsule(x, y, 0.0, 2.75, -5.0, 2.25, 0.38),
            _sd_capsule(x, y, 0.0, 2.75, 4.9, 2.25, 0.38),
            _sd_capsule(x, y, -5.0, 2.25, -5.0, 0.85, 0.36),
            _sd_capsule(x, y, 4.9, 2.25, 4.9, 1.15, 0.36),
        )
        d_ham = _smin(min(_sd_box(x, y, -5.1, -0.85, 3.25, 1.60, 0.38), _sd_box(x, y, -7.9, -0.85, 1.00, 1.92, 0.22)), _sd_box(x, y, -5.1, -3.25, 1.20, 1.40, 0.32), 0.32)
        d_ham = _smin(d_ham, _sd_trapezoid(y, -x, -0.85, 2.0, 1.40, 0.48, 2.3, 0.18), 0.25)
        d_ham_eye = _sd_circle(x, y, -5.1, -0.85, 0.82)

        d_tool = _smin(min(_sd_circle(x, y, 4.9, -0.1, 1.70), _sd_capsule(x, y, 4.9, -0.6, 5.1, -2.9, 1.28)), _sd_trapezoid(x, y, 5.1, -3.15, 3.45, 1.58, 2.65, 0.34), 0.36)
        d_tool = _smin(d_tool, min(_sd_capsule(x, y, 5.4, 0.32, 8.3, 1.10, 0.76), _sd_capsule(x, y, 8.3, 1.10, 9.65, 0.35, 0.36)), 0.28)
        d_tool = _smin(d_tool, _sd_capsule(x, y, 4.4, 0.0, 2.35, 0.58, 0.72), 0.22)
        d_tool_eye = _sd_circle(x, y, 4.9, -0.1, 0.82)

        d_vent = min(_sd_capsule(x, y, -5.1, -4.3, -5.1, -5.9, 0.20), _sd_capsule(x, y, 5.1, -4.2, 5.1, -5.9, 0.20))
        dh = 2.15 * (1.0 - _smoothstep(-0.18, 0.16, d_ham)) * _smoothstep(-0.12, 0.16, d_ham_eye)
        dt = 2.15 * (1.0 - _smoothstep(-0.18, 0.16, d_tool)) * _smoothstep(-0.12, 0.16, d_tool_eye)
        bh = 0.26 * (1.0 - _smoothstep(-1.1, -0.1, d_ham)) * _smoothstep(0.0, 0.45, d_ham_eye)
        bt = 0.26 * (1.0 - _smoothstep(-1.1, -0.1, d_tool)) * _smoothstep(0.0, 0.45, d_tool_eye)
        return max(
            dh + bh,
            dt + bt,
            1.15 * (1.0 - _smoothstep(-0.14, 0.14, d_run)),
            1.85 * (1.0 - _smoothstep(-0.24, 0.20, d_sprue)),
            0.55 * (1.0 - _smoothstep(-0.10, 0.12, d_vent)),
        )

    # 14. ForgeMoldKit.nif — Bloco esculpido em pedra refrataria com cavidades negativas reais (Martelo + Picareta/Machadinha + funil/canais)
    mk_hx, mk_hy, mk_top = 11.4, 7.3, 3.75
    mk_stone, mk_cav = build_rect_slab_split(86, 58, mk_hx, mk_hy, mk_top, kit_cavity_depth, uv_scale=0.068, corner_r=0.95, cav_thresh=0.28)
    mk_iron = Mesh()
    bz, bh, bt = 1.35, 0.72, 0.34
    mk_iron.box(0.0, mk_hy + bt * 0.4, bz, mk_hx + bt, bt * 0.6, bh, uv_scale=0.10)
    mk_iron.box(0.0, -mk_hy - bt * 0.4, bz, mk_hx + bt, bt * 0.6, bh, uv_scale=0.10)
    mk_iron.box(-mk_hx - bt * 0.4, 0.0, bz, bt * 0.6, mk_hy + bt, bh, uv_scale=0.10)
    mk_iron.box(mk_hx + bt * 0.4, 0.0, bz, bt * 0.6, mk_hy + bt, bh, uv_scale=0.10)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            mk_iron.box(sx * (mk_hx - 0.15), sy * (mk_hy - 0.15), 1.65, 0.95, 0.95, 1.68, uv_scale=0.10)
            mk_iron.cylinder((sx * (mk_hx - 0.55), sy * (mk_hy - 0.55), mk_top - 0.1), (sx * (mk_hx - 0.55), sy * (mk_hy - 0.55), mk_top + 0.52), 0.38, segs=10, r1=0.30)
    for rx in (-6.5, 0.0, 6.5):
        mk_iron.sphere((rx, -mk_hy - bt * 0.9, bz), 0.32, 0.22, 0.32, rings=4, segs=8)
        mk_iron.sphere((rx, mk_hy + bt * 0.9, bz), 0.32, 0.22, 0.32, rings=4, segs=8)
    add_forged_handle(mk_iron, -mk_hx - 0.3, 0.0, 1.50, -1.0, span_y=2.2, out_x=1.45)
    add_forged_handle(mk_iron, mk_hx + 0.3, 0.0, 1.50, 1.0, span_y=2.2, out_x=1.45)
    write_nif("ForgeMoldKit", [
        ("MoldKitStone", mk_stone, SKY_STONE, STONE_S),
        ("MoldKitCavity", mk_cav, "mold_stone_cav", STONE_S),
        ("MoldKitIron", mk_iron, SKY_IRON, IRON_S),
    ])

    def shield_cavity_depth(x, y, R):
        dish_mask = 1.0 - _smoothstep(8.75, 9.25, R)
        dish = dish_mask * (1.28 + 0.18 * (1.0 - _clamp(R / 9.0, 0.0, 1.0) ** 2))
        rim_ch = 0.68 * math.exp(-(((R - 8.15) / 0.50) ** 2)) * dish_mask
        mid_ring = 0.42 * math.exp(-(((R - 5.15) / 0.34) ** 2)) * dish_mask
        umbo = 1.28 * math.sqrt(_clamp(1.0 - (R / 2.85) ** 2, 0.0, 1.0))
        umbo_collar = -0.32 * math.exp(-(((R - 3.10) / 0.30) ** 2)) * dish_mask
        dimples = 0.0
        for k in range(4):
            ang = math.pi * 0.25 + k * math.pi * 0.5
            dr = _sd_circle(x, y, math.cos(ang) * 3.85, math.sin(ang) * 3.85, 0.48)
            dimples = max(dimples, 0.58 * (1.0 - _smoothstep(-0.14, 0.16, dr)))
        d_cr = min(_sd_capsule(x, y, -8.35, 0.0, 8.35, 0.0, 0.72), _sd_capsule(x, y, 0.0, -8.35, 0.0, 8.35, 0.72))
        cross = 0.68 * (1.0 - _smoothstep(-0.15, 0.16, d_cr)) * dish_mask
        sprue = 1.42 * (1.0 - _smoothstep(-0.18, 0.18, _sd_capsule(x, y, 0.0, 8.6, 0.0, 10.75, 0.90)))
        return max(dish + rim_ch + mid_ring + umbo + umbo_collar + cross + dimples, sprue)

    # 15. ForgeMoldShield.nif — Laje circular esculpida em pedra nordica com cavidade profunda de Escudo (aro, cruz nordica, rebites e umbo)
    ms_rad, ms_top = 11.5, 3.70
    ms_stone, ms_cav = build_polar_slab_split(50, 84, ms_rad, ms_top, shield_cavity_depth, uv_scale=0.068, cav_thresh=0.28)
    ms_iron = Mesh()
    ms_iron.cylinder((0.0, 0.0, 0.50), (0.0, 0.0, 2.25), ms_rad + 0.34, segs=44, caps=False, r1=ms_rad + 0.34)
    ms_iron.cylinder((0.0, 0.0, 2.25), (0.0, 0.0, 2.40), ms_rad + 0.34, segs=44, caps=False, r1=ms_rad + 0.12)
    for k in range(8):
        ang = 2.0 * math.pi * k / 8.0 + math.pi / 8.0
        ms_iron.sphere((math.cos(ang) * (ms_rad + 0.36), math.sin(ang) * (ms_rad + 0.36), 1.38), 0.40, 0.40, 0.40, rings=5, segs=8)
    add_forged_handle(ms_iron, -(ms_rad + 0.25), 0.0, 1.40, -1.0, span_y=2.4, out_x=1.55)
    add_forged_handle(ms_iron, ms_rad + 0.25, 0.0, 1.40, 1.0, span_y=2.4, out_x=1.55)
    write_nif("ForgeMoldShield", [
        ("MoldShieldStone", ms_stone, SKY_STONE, STONE_S),
        ("MoldShieldCavity", ms_cav, "mold_stone_cav", STONE_S),
        ("MoldShieldIron", ms_iron, SKY_IRON, IRON_S),
    ])

    def armor_cavity_depth(x, y):
        d_plate = _smin(_smin(_sd_trapezoid(x, y, 0.0, 2.85, 6.9, 7.75, 5.1, 1.10), _sd_trapezoid(x, y, 0.0, -2.2, 4.65, 6.9, 6.65, 0.90), 0.60), _sd_trapezoid(x, y, 0.0, -5.85, 1.45, 4.75, 2.45, 0.50), 0.42)
        d_plate = max(d_plate, -_sd_circle(x, y, -8.35, 2.20, 2.55), -_sd_circle(x, y, 8.35, 2.20, 2.55), -_sd_circle(x, y, 0.0, 6.00, 2.48))
        d_sprue = _sd_circle(x, y, 0.0, 7.75, 1.48)
        d_runs = min(_sd_capsule(x, y, -0.6, 7.25, -3.7, 5.1, 0.50), _sd_capsule(x, y, 0.6, 7.25, 3.7, 5.1, 0.50))
        d_vents = min(_sd_capsule(x, y, -3.4, -5.8, -5.3, -7.8, 0.22), _sd_capsule(x, y, 3.4, -5.8, 5.3, -7.8, 0.22))
        base_d = 1.95 * (1.0 - _smoothstep(-0.20, 0.16, d_plate))
        inside = 1.0 - _smoothstep(-0.75, -0.05, d_plate)
        ax = abs(x)
        ridge = 0.48 * math.exp(-((x / 1.15) ** 2)) * _smoothstep(-5.8, -1.5, y) * (1.0 - _smoothstep(2.6, 4.6, y))
        vf1 = 0.34 * math.exp(-((abs(y - (1.8 - ax * 0.42)) / 0.46) ** 2)) * (1.0 - _smoothstep(4.2, 5.5, ax))
        vf2 = 0.28 * math.exp(-((abs(y - (-1.3 - ax * 0.35)) / 0.44) ** 2)) * (1.0 - _smoothstep(3.6, 4.9, ax))
        rim_g = 0.24 * math.exp(-(((d_plate + 0.85) / 0.32) ** 2))
        return max(
            base_d + inside * (ridge + vf1 + vf2 + rim_g),
            1.75 * (1.0 - _smoothstep(-0.22, 0.18, d_sprue)),
            1.25 * (1.0 - _smoothstep(-0.14, 0.14, d_runs)),
            0.55 * (1.0 - _smoothstep(-0.10, 0.12, d_vents)),
        )

    def write_clay_armor_mold(nif_name, cavity_fn):
        m_clay, m_cav = build_rect_slab_split(84, 78, ma_hx, ma_hy, ma_top, cavity_fn, uv_scale=0.062, corner_r=1.0, cav_thresh=0.30)
        m_iron = Mesh()
        abz, abh, abt = 1.45, 0.80, 0.38
        m_iron.box(0.0, ma_hy + abt * 0.4, abz, ma_hx + abt, abt * 0.6, abh, uv_scale=0.09)
        m_iron.box(0.0, -ma_hy - abt * 0.4, abz, ma_hx + abt, abt * 0.6, abh, uv_scale=0.09)
        m_iron.box(-ma_hx - abt * 0.4, 0.0, abz, abt * 0.6, ma_hy + abt, abh, uv_scale=0.09)
        m_iron.box(ma_hx + abt * 0.4, 0.0, abz, abt * 0.6, ma_hy + abt, abh, uv_scale=0.09)
        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                m_iron.box(sx * (ma_hx - 0.15), sy * (ma_hy - 0.15), 1.82, 1.05, 1.05, 1.84, uv_scale=0.09)
                m_iron.cylinder((sx * (ma_hx - 0.55), sy * (ma_hy - 0.55), ma_top - 0.1), (sx * (ma_hx - 0.55), sy * (ma_hy - 0.55), ma_top + 0.56), 0.42, segs=10, r1=0.32)
        for rx in (-5.5, 0.0, 5.5):
            m_iron.sphere((rx, -ma_hy - abt * 0.9, abz), 0.34, 0.24, 0.34, rings=4, segs=8)
            m_iron.sphere((rx, ma_hy + abt * 0.9, abz), 0.34, 0.24, 0.34, rings=4, segs=8)
        add_forged_handle(m_iron, -ma_hx - 0.35, 0.0, 1.60, -1.0, span_y=2.8, out_x=1.65)
        add_forged_handle(m_iron, ma_hx + 0.35, 0.0, 1.60, 1.0, span_y=2.8, out_x=1.65)
        write_nif(nif_name, [
            (nif_name + "Clay", m_clay, "mold_clay", STONE_S),
            (nif_name + "Cavity", m_cav, "mold_clay_cav", STONE_S),
            (nif_name + "Iron", m_iron, SKY_IRON, IRON_S),
        ])

    # 16. ForgeMoldArmor.nif — Laje pesada em argila refrataria ocre com cavidade anatomica funda de Peitoral Nordico
    ma_hx, ma_hy, ma_top = 11.0, 9.9, 3.95
    write_clay_armor_mold("ForgeMoldArmor", armor_cavity_depth)

    # 16b. ForgeMoldHelmet.nif — Molde de Capacete Redondo Universal (calota hemisferica com faixa frontal e crista suave)
    def helmet_cavity_depth(x, y):
        # Silhueta oval-redonda limpa de calota de capacete medieval (sem recortes em U estranhos)
        r_ov = math.hypot(x / 6.35, (y + 0.35) / 6.85)
        d_cap = (r_ov - 1.0) * 6.5
        d_sprue = _sd_circle(x, y, 0.0, 8.05, 1.35)
        d_runs = _sd_capsule(x, y, 0.0, 7.55, 0.0, 6.20, 0.55)
        d_vents = min(_sd_capsule(x, y, -3.5, -6.5, -5.0, -8.1, 0.22), _sd_capsule(x, y, 3.5, -6.5, 5.0, -8.1, 0.22))
        base_d = 2.05 * (1.0 - _smoothstep(-0.22, 0.18, d_cap))
        inside = 1.0 - _smoothstep(-0.75, -0.05, d_cap)
        # Relevo interno suave: bacia hemisferica mais funda no centro + faixa de coroa + crista sagital
        bowl = 0.65 * max(0.0, 1.0 - r_ov * r_ov)
        crest = 0.32 * math.exp(-((x / 0.85) ** 2)) * (1.0 - _smoothstep(0.85, 1.0, r_ov))
        band = 0.26 * math.exp(-(((r_ov - 0.84) / 0.08) ** 2))
        return max(
            base_d + inside * (bowl + crest + band),
            1.75 * (1.0 - _smoothstep(-0.22, 0.18, d_sprue)),
            1.25 * (1.0 - _smoothstep(-0.14, 0.14, d_runs)),
            0.55 * (1.0 - _smoothstep(-0.10, 0.12, d_vents)),
        )

    write_clay_armor_mold("ForgeMoldHelmet", helmet_cavity_depth)

    # 16c. ForgeMoldBoots.nif — Molde de Par de Botas / Grevas Blindadas (duas pecas espelhadas lado a lado)
    def boots_cavity_depth(x, y):
        def one_boot(bx, by):
            d_knee = _sd_circle(bx, by, 0.0, 4.15, 2.35)
            d_shin = _sd_trapezoid(bx, by, 0.0, 0.65, 3.65, 2.35, 1.90, 0.55)
            d_foot = _sd_trapezoid(bx, by, 0.25, -4.15, 2.25, 1.95, 2.45, 0.85)
            return _smin(_smin(d_knee, d_shin, 0.55), d_foot, 0.65)
        d_pair = min(one_boot(-(x + 4.35), y), one_boot(x - 4.35, y))
        d_sprue = _sd_circle(x, y, 0.0, 7.80, 1.40)
        d_runs = min(_sd_capsule(x, y, -0.5, 7.25, -4.35, 5.85, 0.46), _sd_capsule(x, y, 0.5, 7.25, 4.35, 5.85, 0.46))
        d_vents = min(_sd_capsule(x, y, -4.35, -6.1, -5.2, -7.9, 0.22), _sd_capsule(x, y, 4.35, -6.1, 5.2, -7.9, 0.22))
        base_d = 1.92 * (1.0 - _smoothstep(-0.20, 0.16, d_pair))
        inside = 1.0 - _smoothstep(-0.75, -0.05, d_pair)
        lx = abs(x) - 4.35
        keel = 0.36 * math.exp(-((lx / 0.62) ** 2)) * _smoothstep(-4.8, -1.5, y) * (1.0 - _smoothstep(3.5, 5.4, y))
        ankle = 0.24 * math.exp(-(((y + 2.15) / 0.48) ** 2)) * (1.0 - _smoothstep(1.8, 2.6, abs(lx)))
        return max(
            base_d + inside * (keel + ankle),
            1.75 * (1.0 - _smoothstep(-0.22, 0.18, d_sprue)),
            1.22 * (1.0 - _smoothstep(-0.14, 0.14, d_runs)),
            0.55 * (1.0 - _smoothstep(-0.10, 0.12, d_vents)),
        )

    write_clay_armor_mold("ForgeMoldBoots", boots_cavity_depth)

    # 16d. ForgeMoldGauntlets.nif — Molde de Par de Manoplas / Bracadeiras Blindadas (duas manoplas espelhadas)
    def gauntlets_cavity_depth(x, y):
        def one_gauntlet(gx, gy):
            d_fingers = _sd_trapezoid(gx, gy, 0.15, 3.75, 2.25, 1.55, 2.05, 0.72)
            d_thumb = _sd_capsule(gx, gy, -1.65, 1.65, -2.55, 3.15, 0.68)
            d_palm = _sd_box(gx, gy, 0.0, 0.95, 2.15, 1.75, 0.58)
            d_cuff = _sd_trapezoid(gx, gy, 0.0, -3.55, 3.05, 1.85, 2.70, 0.62)
            return _smin(_smin(_smin(d_fingers, d_palm, 0.45), d_thumb, 0.38), d_cuff, 0.55)
        d_pair = min(one_gauntlet(-(x + 4.45), y), one_gauntlet(x - 4.45, y))
        d_sprue = _sd_circle(x, y, 0.0, 7.85, 1.40)
        d_runs = min(_sd_capsule(x, y, -0.5, 7.30, -4.45, 5.65, 0.46), _sd_capsule(x, y, 0.5, 7.30, 4.45, 5.65, 0.46))
        d_vents = min(_sd_capsule(x, y, -4.45, -6.2, -5.2, -7.9, 0.22), _sd_capsule(x, y, 4.45, -6.2, 5.2, -7.9, 0.22))
        base_d = 1.90 * (1.0 - _smoothstep(-0.20, 0.16, d_pair))
        inside = 1.0 - _smoothstep(-0.75, -0.05, d_pair)
        lx = abs(x) - 4.45
        knuckle = 0.34 * math.exp(-(((y - 2.35) / 0.45) ** 2)) * (1.0 - _smoothstep(1.8, 2.6, abs(lx)))
        cuff_rib = 0.28 * math.exp(-((lx / 0.65) ** 2)) * _smoothstep(-5.8, -3.8, y) * (1.0 - _smoothstep(-1.0, 0.4, y))
        return max(
            base_d + inside * (knuckle + cuff_rib),
            1.75 * (1.0 - _smoothstep(-0.22, 0.18, d_sprue)),
            1.22 * (1.0 - _smoothstep(-0.14, 0.14, d_runs)),
            0.55 * (1.0 - _smoothstep(-0.10, 0.12, d_vents)),
        )

    write_clay_armor_mold("ForgeMoldGauntlets", gauntlets_cavity_depth)

    # 17. ForgeMoldPad.nif — Base refrataria limpa de apoio no centro da bancada frontal (onde o molde escolhido pousa)
    mp_pad = Mesh()
    mp_pad.box(0.0, 0.0, 0.32, 16.5, 13.5, 0.32, uv_scale=0.07)
    mp_rivets = Mesh()
    for rx in (-15.0, 15.0):
        for ry in (-12.0, 12.0):
            mp_rivets.cylinder((rx, ry, 0.55), (rx, ry, 0.88), 0.55, segs=10, r1=0.42)
    write_nif("ForgeMoldPad", [("CastingPad", mp_pad, "mold_stone_cav", STONE_S), ("PadRivets", mp_rivets, SKY_IRON, IRON_S)])

    # 18. ForgeCoalPile.nif — Fallback da pilha de carvao escura
    cp = Mesh()
    cp.sphere((0.0, 0.0, 1.8), 11.0, 9.5, 4.2, rings=7, segs=16)
    for k in range(20):
        ang = k * 2.39996
        rad = 1.6 + (k % 5) * 1.85
        cp.sphere((math.cos(ang) * rad, math.sin(ang) * rad * 0.85, 2.2 + (k % 4) * 1.1),
                  2.1 + (k % 3) * 0.4, 1.8 + (k % 2) * 0.4, 1.35, rings=5, segs=8)
    write_nif("ForgeCoalPile", [("CoalPile", cp, "soot", SOOT_S)])

    # 19. ForgeIngotBox.nif — Fallback da caixa de lingotes
    ib_wood = Mesh()
    ib_wood.box(0.0, 0.0, 0.8, 13.0, 9.5, 0.8, uv_scale=0.07)
    ib_wood.box(0.0, 8.7, 4.2, 13.0, 0.8, 3.6, uv_scale=0.07)
    ib_wood.box(0.0, -8.7, 4.2, 13.0, 0.8, 3.6, uv_scale=0.07)
    ib_wood.box(-12.2, 0.0, 4.2, 0.8, 8.0, 3.6, uv_scale=0.07)
    ib_wood.box(12.2, 0.0, 4.2, 0.8, 8.0, 3.6, uv_scale=0.07)
    ib_ingots = Mesh()
    for ix in (-7.2, 0.0, 7.2):
        for iy in (-3.6, 3.6):
            ib_ingots.box(ix, iy, 2.7, 2.6, 1.4, 1.1, uv_scale=0.14)
    ib_ingots.box(-3.6, 0.0, 4.8, 2.6, 1.4, 1.1, uv_scale=0.14)
    ib_ingots.box(3.6, 0.0, 4.8, 2.6, 1.4, 1.1, uv_scale=0.14)
    write_nif("ForgeIngotBox", [("BoxWood", ib_wood, "textures\\architecture\\whiterun\\wrwoodplanks01", WOOD_S), ("BoxIngots", ib_ingots, "iron", STEEL_S)])

    # 20. ForgeStoneFloor.nif — Chao amplo de pedra do Skyrim/Skyland (topo em z=0) para nada flutuar
    sfloor = Mesh()
    # Grid 6x4 de blocos de piso para evitar UV/precisao ruim e manter iluminacao/sombra uniforme
    gx, gy = 6, 4
    w_tot, d_tot = 960.0, 560.0
    tw, td = w_tot / gx, d_tot / gy
    for ix in range(gx):
        for iy in range(gy):
            x0 = -w_tot * 0.5 + ix * tw
            x1 = x0 + tw
            y0 = -d_tot * 0.5 + iy * td
            y1 = y0 + td
            u0, u1 = x0 * 0.011, x1 * 0.011
            v0, v1 = y0 * 0.011, y1 * 0.011
            sfloor.quad([(x0, y0, 0.0), (x1, y0, 0.0), (x1, y1, 0.0), (x0, y1, 0.0)],
                        [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], (0, 0, 1))
    write_nif("ForgeStoneFloor", [("StoneFloor", sfloor, "textures\\architecture\\whiterun\\wrstonefloor01", STONE_S)])

    # 21. ForgeCoalChunk.nif — Punhado de carvao 3D com textura real de carvao do SMIM/Skyland
    SKY_COAL = "textures\\smim\\clutter\\charcoal\\charcoal01"
    SKY_SACK = "textures\\clutter\\containers\\miscbag01"
    chunk = Mesh()
    chunk.sphere((0.0, 0.0, 0.0), 2.8, 2.4, 2.0, rings=5, segs=9)
    chunk.sphere((1.9, 1.1, 0.4), 1.9, 1.6, 1.4, rings=4, segs=8)
    chunk.sphere((-1.8, -0.9, 0.5), 2.0, 1.7, 1.5, rings=4, segs=8)
    chunk.sphere((0.4, -1.6, 1.0), 1.5, 1.4, 1.2, rings=4, segs=7)
    write_nif("ForgeCoalChunk", [("CoalChunk", chunk, SKY_COAL, SOOT_S)])

    # 21b. ForgeCoalSack.nif — Saco de estopa aberto com boca dobrada e pedacos de carvao transbordando (2a foto!)
    sack_cloth = Mesh()
    sack_prof = [
        (0.01, 0.0),
        (11.5, 0.0),   # base apoiada no chao
        (13.8, 3.2),   # barriga cheia embaixo
        (14.4, 8.2),
        (13.0, 13.8),  # afina levemente ate a boca
        (11.6, 17.6),
        (13.4, 19.8),  # dobra arregaçada pra fora (colarinho da boca!)
        (14.2, 18.6),
        (13.9, 15.8),  # borda dobrada caida para baixo
        (12.6, 15.5),
        (12.2, 18.4),  # volta subindo por dentro da dobra
        (10.6, 19.4),  # boca interna aberta
        (10.0, 13.5),  # interior escuro do saco
    ]
    sack_rings = []
    n_seg = 24
    for k, (r, h) in enumerate(sack_prof):
        ring = []
        # Ondulacoes sutis de pano/estopa cheia (nao cilindro rigido!)
        for i in range(n_seg):
            ang = 2.0 * math.pi * i / n_seg
            wob = 1.0 + 0.065 * math.sin(ang * 3.0 + h * 0.12) + 0.045 * math.cos(ang * 5.0 - h * 0.08)
            if k == 0:
                wob = 1.0
            # Leve aba baixa em um canto como saco de estopa apoiado no chao
            corner = 1.0 + (0.14 * max(0.0, math.cos(ang - 0.8)) if k in (1, 2) else 0.0)
            rr = r * wob * corner
            hh = h + (0.55 * math.sin(ang * 2.0 + 0.4) if k in (6, 7, 8, 9, 10, 11) else 0.0)
            ring.append((math.cos(ang) * rr, math.sin(ang) * rr, max(0.0, hh)))
        sack_rings.append(ring)
    sack_cloth.loft(sack_rings, closed_u=True, cap_start=True, cap_end=False)

    sack_coals = Mesh()
    # Base cheia de carvao dentro da boca do saco
    sack_coals.sphere((0.0, 0.0, 16.5), 10.2, 10.0, 4.2, rings=6, segs=12)
    # 11 blocos angulares de carvao transbordando na boca aberta (facetados como carvao real!)
    coal_lumps = [
        (-3.2,  1.8, 21.6, 4.1, 3.3, 3.6),
        ( 2.8,  2.6, 21.0, 3.9, 3.5, 3.2),
        ( 0.4, -2.5, 22.4, 4.4, 3.4, 3.8),
        (-5.6, -2.2, 19.6, 3.4, 3.0, 2.8),
        ( 5.4, -1.8, 19.8, 3.5, 3.1, 2.9),
        (-1.2,  5.6, 19.4, 3.3, 2.9, 2.7),
        ( 3.2,  5.4, 18.8, 2.9, 2.8, 2.4),
        (-4.8,  4.2, 19.0, 3.0, 2.7, 2.5),
        ( 0.8,  1.4, 24.4, 3.2, 2.7, 2.9),
        (-2.6, -5.2, 18.9, 3.1, 2.6, 2.4),
        ( 4.2, -4.8, 18.6, 2.8, 2.6, 2.3),
    ]
    for cx, cy, cz, rx, ry, rz in coal_lumps:
        sack_coals.sphere((cx, cy, cz), rx, ry, rz, rings=4, segs=7)
    write_nif("ForgeCoalSack", [
        ("SackCloth", sack_cloth, SKY_SACK, WOOD_S),
        ("SackCoals", sack_coals, SKY_COAL, SOOT_S),
    ])

    # 22..53. 8 Shapes organicos/chanfrados para tipos de arma (4 estagios progressivos cada: _1 .. _4!)
    # Todas as armas orientadas ao longo do eixo X (cabo/espiga em -X, ponta/cabeca em +X, apoiadas em z >= 0)
    # Usa texturas reais do Skyrim/Skyland AIO: ferro plano continuo (whflatiron1 2K) e couro continuo (leather01 1K)!
    SKY_LEATHER = "textures\\clutter\\common\\leather01"

    def write_shape(fname, mesh):
        write_nif(fname, [("WeaponShape", mesh, SKY_IRON, STEEL_S)])

    def diamond_ring(x, yc, zc, hy, hz, edge_ratio=0.18):
        """Perfil refinado de lamina forjada com 2 gumes afiados, chanfro e sulco central (fuller)!"""
        ey = hy * max(0.28, edge_ratio * 1.45)
        fy = hy * 0.16
        fuller_z = hz * (0.76 if hy > 0.72 else 0.96)
        return [
            (x, yc + hy, zc),                      # gume +Y
            (x, yc + ey, zc + hz),                 # crista chanfro +Y
            (x, yc + fy, zc + fuller_z),           # borda sulco central +Y
            (x, yc,      zc + fuller_z * 0.92),    # centro do sulco (fuller)
            (x, yc - fy, zc + fuller_z),           # borda sulco central -Y
            (x, yc - ey, zc + hz),                 # crista chanfro -Y
            (x, yc - hy, zc),                      # gume -Y
            (x, yc - ey, zc - hz * 0.52),          # base -Y
            (x, yc,      zc - hz * 0.58),          # espinha inferior
            (x, yc + ey, zc - hz * 0.52),          # base +Y
        ]

    def add_faceted_pommel(mesh, x_end, zc, r, length=1.55):
        """Pomo octogonal facetado com colarinho chanfrado (substitui esfera simples!)."""
        mesh.loft([
            oct_ring(x_end + length * 0.45, 0.0, zc, r * 0.55, r * 0.48),
            oct_ring(x_end + length * 0.12, 0.0, zc, r * 0.96, r * 0.72),
            oct_ring(x_end - length * 0.25, 0.0, zc, r * 1.04, r * 0.78),
            oct_ring(x_end - length * 0.62, 0.0, zc, r * 0.76, r * 0.56),
            oct_ring(x_end - length * 0.85, 0.0, zc, r * 0.24, r * 0.20),
        ], closed_u=True, cap_start=True, cap_end=True)

    def oct_ring(x, yc, zc, ry, rz):
        """Perfil octogonal chanfrado (cabos, hastes, martelos, trilhos)."""
        pts = []
        for k in range(8):
            ang = 2.0 * math.pi * k / 8.0 + math.pi / 8.0
            pts.append((x, yc + math.cos(ang) * ry, zc + math.sin(ang) * rz))
        return pts

    def blade_loft(mesh, specs):
        """specs: lista de (x, hy, hz, edge_ratio) — cria lamina afiada chanfrada continua."""
        zc_base = max(s[2] for s in specs) * 0.65
        rings = [diamond_ring(x, 0.0, zc_base, hy, hz, er) for (x, hy, hz, er) in specs]
        mesh.loft(rings, closed_u=True, cap_start=True, cap_end=True)
        return zc_base

    def add_curved_guard(mesh, gx, zc, half_span, thick_x, thick_z, curve_x=0.8):
        """Guarda de espada curvada/chanfrada elegante (nao quadrada)."""
        rings = []
        steps = 7
        for i in range(steps + 1):
            t = -1.0 + 2.0 * i / steps
            y = t * half_span
            cx = gx + curve_x * (t * t)
            r = thick_x * (1.0 - 0.35 * abs(t))
            rz = thick_z * (1.0 - 0.25 * abs(t))
            # Perfil no plano XZ ao longo de Y
            rings.append([
                (cx + r, y, zc),
                (cx, y, zc + rz),
                (cx - r, y, zc),
                (cx, y, zc - rz),
            ])
        mesh.loft(rings, closed_u=True, cap_start=True, cap_end=True)

    def add_axe_blade(mesh, x0, y_sign, zc, width_x, reach_y, flare, thick_z, stages_n=6):
        """Lamina curva de machado em leque afiado (perfil em cunha/losango fino no gume)."""
        rings = []
        for i in range(stages_n + 1):
            t = i / stages_n
            y = y_sign * (0.7 + t * reach_y)
            # Curva em arco crescente na ponta do gume
            hx = width_x * (0.42 + 0.58 * (t ** 1.25) * flare)
            # Espessura afina ate o gume afiado!
            hz = thick_z * (1.0 - 0.86 * (t ** 1.1))
            hz = max(0.06, hz)
            shift_x = 0.6 * (t ** 1.5)
            rings.append([
                (x0 + shift_x + hx, y, zc),
                (x0 + shift_x + hx * 0.45, y, zc + hz),
                (x0 + shift_x - hx * 0.45, y, zc + hz),
                (x0 + shift_x - hx, y, zc),
                (x0 + shift_x - hx * 0.45, y, zc - hz * 0.6),
                (x0 + shift_x + hx * 0.45, y, zc - hz * 0.6),
            ])
        mesh.loft(rings, closed_u=True, cap_start=True, cap_end=True)

    # ---- 1) ADAGA (Dagger) — 4 estagios ----
    # S1: barra achatada afinando numa ponta
    m = Mesh()
    blade_loft(m, [(-5.0, 1.35, 0.78, 0.65), (-1.0, 1.40, 0.72, 0.60), (3.5, 1.15, 0.58, 0.50), (6.2, 0.55, 0.35, 0.35)])
    write_shape("Shape_Dagger_1", m)
    # S2: esboco com espiga e lamina alongada
    m = Mesh()
    blade_loft(m, [(-5.8, 0.55, 0.46, 0.65), (-2.2, 0.65, 0.48, 0.60), (-1.4, 1.25, 0.50, 0.35), (2.8, 1.05, 0.38, 0.25), (6.2, 0.55, 0.24, 0.16), (7.6, 0.08, 0.08, 0.1)])
    write_shape("Shape_Dagger_2", m)
    # S3: lamina chanfrada + guarda curta surgindo
    m = Mesh()
    zc = blade_loft(m, [(-6.2, 0.45, 0.38, 0.6), (-2.0, 0.52, 0.40, 0.5), (-1.3, 1.28, 0.40, 0.20), (3.2, 0.98, 0.32, 0.14), (6.5, 0.48, 0.20, 0.10), (8.2, 0.05, 0.06, 0.08)])
    add_curved_guard(m, -1.8, zc, 1.9, 0.45, 0.48, 0.35)
    write_shape("Shape_Dagger_3", m)
    # S4: adaga refinada quase final (lamina afiada com sulco, guarda elegante + espiga pronta para receber o cabo!)
    m = Mesh()
    zc = blade_loft(m, [(-6.4, 0.36, 0.30, 0.50), (-2.1, 0.44, 0.34, 0.42), (-1.4, 1.18, 0.34, 0.14), (2.8, 0.92, 0.26, 0.10), (6.4, 0.46, 0.18, 0.08), (8.6, 0.04, 0.05, 0.05)])
    add_curved_guard(m, -1.9, zc, 2.25, 0.48, 0.46, 0.50)
    write_shape("Shape_Dagger_4", m)

    # ---- 2) ESPADA (Sword) — 4 estagios (proporcao esguia e realista casando com as espadas reais do Skyrim!) ----
    m = Mesh()
    blade_loft(m, [(-7.4, 1.05, 0.62, 0.65), (0.0, 1.02, 0.56, 0.60), (6.6, 0.88, 0.46, 0.50), (9.4, 0.46, 0.30, 0.35)])
    write_shape("Shape_Sword_1", m)
    m = Mesh()
    blade_loft(m, [(-9.2, 0.38, 0.34, 0.60), (-4.4, 0.46, 0.36, 0.52), (-3.5, 0.84, 0.36, 0.28), (3.5, 0.76, 0.30, 0.22), (8.8, 0.50, 0.22, 0.16), (11.2, 0.08, 0.07, 0.10)])
    write_shape("Shape_Sword_2", m)
    m = Mesh()
    zc = blade_loft(m, [(-10.0, 0.32, 0.28, 0.55), (-4.6, 0.38, 0.30, 0.45), (-3.8, 0.78, 0.30, 0.16), (4.6, 0.68, 0.24, 0.12), (10.0, 0.44, 0.18, 0.10), (12.4, 0.04, 0.05, 0.06)])
    add_curved_guard(m, -4.3, zc, 2.35, 0.42, 0.40, 0.36)
    write_shape("Shape_Sword_3", m)
    m = Mesh()
    zc = blade_loft(m, [(-10.4, 0.28, 0.24, 0.50), (-4.8, 0.35, 0.28, 0.42), (-4.0, 0.74, 0.26, 0.12), (5.0, 0.64, 0.22, 0.09), (10.6, 0.40, 0.15, 0.08), (13.2, 0.03, 0.04, 0.05)])
    add_curved_guard(m, -4.5, zc, 2.85, 0.44, 0.42, 0.48)
    write_shape("Shape_Sword_4", m)

    # ---- 3) MACHADO (WarAxe) — 4 estagios ----
    m = Mesh()
    m.loft([oct_ring(-5.5, 0.0, 0.95, 1.05, 0.85), oct_ring(0.5, 0.2, 0.95, 1.45, 0.82), oct_ring(4.8, 0.8, 0.90, 2.25, 0.74)], True, True, True)
    write_shape("Shape_WarAxe_1", m)
    m = Mesh()
    m.loft([oct_ring(-7.0, 0.0, 0.85, 0.78, 0.75), oct_ring(3.6, 0.0, 0.85, 0.88, 0.78)], True, True, True)
    add_axe_blade(m, 1.8, 1.0, 0.85, 2.2, 3.4, 1.25, 0.72)
    write_shape("Shape_WarAxe_2", m)
    m = Mesh()
    m.loft([oct_ring(-7.8, 0.0, 0.85, 0.68, 0.68), oct_ring(4.0, 0.0, 0.85, 0.82, 0.78)], True, True, True)
    add_axe_blade(m, 2.0, 1.0, 0.85, 2.8, 4.8, 1.48, 0.66)
    m.loft([oct_ring(1.8, -0.7, 0.85, 0.65, 0.55), oct_ring(1.8, -2.1, 0.85, 0.45, 0.42)], True, True, True)
    write_shape("Shape_WarAxe_3", m)
    m = Mesh()
    m.loft([oct_ring(-8.4, 0.0, 0.85, 0.62, 0.62), oct_ring(4.2, 0.0, 0.85, 0.86, 0.82)], True, True, True)
    add_axe_blade(m, 2.1, 1.0, 0.85, 3.3, 5.8, 1.65, 0.62)
    # Espigao traseiro elegante + pomo facetado
    m.cylinder((2.0, -0.7, 0.85), (2.0, -2.9, 0.85), 0.62, segs=8, r1=0.18)
    add_faceted_pommel(m, -8.6, 0.85, 0.78, 1.30)
    write_shape("Shape_WarAxe_4", m)

    # ---- 4) MACA (Mace) — 4 estagios ----
    m = Mesh()
    m.loft([oct_ring(-6.0, 0.0, 1.05, 0.95, 0.95), oct_ring(0.5, 0.0, 1.05, 1.15, 1.05), oct_ring(5.8, 0.0, 1.15, 1.75, 1.35)], True, True, True)
    write_shape("Shape_Mace_1", m)
    m = Mesh()
    m.loft([oct_ring(-7.4, 0.0, 1.05, 0.68, 0.68), oct_ring(1.5, 0.0, 1.05, 0.80, 0.78), oct_ring(3.6, 0.0, 1.20, 1.75, 1.45), oct_ring(6.8, 0.0, 1.15, 1.40, 1.18), oct_ring(8.2, 0.0, 1.10, 0.45, 0.45)], True, True, True)
    write_shape("Shape_Mace_2", m)
    for stage_idx, fl_scale in ((3, 0.78), (4, 1.05)):
        m = Mesh()
        m.loft([oct_ring(-8.2, 0.0, 1.10, 0.60, 0.60), oct_ring(1.8, 0.0, 1.10, 0.75, 0.75), oct_ring(3.2, 0.0, 1.18, 1.35, 1.18), oct_ring(6.8, 0.0, 1.18, 1.15, 1.02), oct_ring(8.8, 0.0, 1.12, 0.25, 0.25)], True, True, True)
        # 6 aletas chanfradas afiadas em torno da cabeca
        for k in range(6):
            ang = 2.0 * math.pi * k / 6.0
            cy, cz = math.cos(ang), math.sin(ang)
            rings = []
            for ti, (x_f, r_f, th_f) in enumerate([(2.4, 0.95, 0.22), (4.6, 2.25 * fl_scale, 0.14), (6.8, 1.95 * fl_scale, 0.12), (7.9, 0.85, 0.10)]):
                # Secao fina da aleta
                py, pz = cy * r_f, 1.18 + cz * r_f * 0.82
                ty, tz = -cz * th_f, cy * th_f
                by, bz = cy * 0.75, 1.18 + cz * 0.75 * 0.82
                rings.append([
                    (x_f, py, pz),
                    (x_f, by + ty, bz + tz),
                    (x_f, by - ty, bz - tz),
                ])
            m.loft(rings, True, True, True)
        if stage_idx == 4:
            m.sphere((-8.6, 0.0, 1.10), 0.82, 0.82, 0.82, rings=5, segs=10)
        write_shape(f"Shape_Mace_{stage_idx}", m)

    # ---- 5) MACHADO DE BATALHA (Battleaxe) — 4 estagios ----
    m = Mesh()
    m.loft([oct_ring(-7.5, 0.0, 0.98, 0.95, 0.88), oct_ring(1.5, 0.0, 0.98, 1.45, 0.92), oct_ring(5.8, 0.0, 0.95, 3.1, 0.82)], True, True, True)
    write_shape("Shape_Battleaxe_1", m)
    m = Mesh()
    m.loft([oct_ring(-9.0, 0.0, 0.92, 0.72, 0.72), oct_ring(5.2, 0.0, 0.92, 0.90, 0.82)], True, True, True)
    add_axe_blade(m, 3.0, 1.0, 0.92, 2.6, 3.8, 1.32, 0.70)
    add_axe_blade(m, 3.0, -1.0, 0.92, 2.6, 3.8, 1.32, 0.70)
    write_shape("Shape_Battleaxe_2", m)
    m = Mesh()
    m.loft([oct_ring(-9.8, 0.0, 0.92, 0.68, 0.68), oct_ring(6.0, 0.0, 0.92, 0.88, 0.82)], True, True, True)
    add_axe_blade(m, 3.2, 1.0, 0.92, 3.2, 5.2, 1.55, 0.64)
    add_axe_blade(m, 3.2, -1.0, 0.92, 3.2, 5.2, 1.55, 0.64)
    write_shape("Shape_Battleaxe_3", m)
    m = Mesh()
    m.loft([oct_ring(-10.5, 0.0, 0.92, 0.64, 0.64), oct_ring(6.6, 0.0, 0.92, 0.92, 0.85), oct_ring(8.4, 0.0, 0.92, 0.18, 0.18)], True, True, True)
    add_axe_blade(m, 3.4, 1.0, 0.92, 3.8, 6.2, 1.72, 0.60)
    add_axe_blade(m, 3.4, -1.0, 0.92, 3.8, 6.2, 1.72, 0.60)
    m.sphere((-10.9, 0.0, 0.92), 0.85, 0.85, 0.85, rings=5, segs=10)
    write_shape("Shape_Battleaxe_4", m)

    # ---- 6) ESPADA GRANDE (Greatsword) — 4 estagios (proporcao esguia de montante real + espiga limpa!) ----
    m = Mesh()
    blade_loft(m, [(-9.5, 1.15, 0.66, 0.65), (0.0, 1.12, 0.60, 0.58), (8.6, 0.96, 0.48, 0.48), (12.2, 0.52, 0.32, 0.34)])
    write_shape("Shape_Greatsword_1", m)
    m = Mesh()
    blade_loft(m, [(-11.6, 0.42, 0.36, 0.60), (-5.4, 0.50, 0.38, 0.52), (-4.3, 0.94, 0.38, 0.26), (5.0, 0.84, 0.32, 0.20), (11.6, 0.56, 0.22, 0.14), (14.2, 0.08, 0.07, 0.10)])
    write_shape("Shape_Greatsword_2", m)
    m = Mesh()
    zc = blade_loft(m, [(-12.2, 0.34, 0.30, 0.55), (-5.6, 0.42, 0.32, 0.45), (-4.6, 0.86, 0.32, 0.16), (6.0, 0.76, 0.26, 0.12), (12.6, 0.48, 0.18, 0.09), (15.4, 0.04, 0.05, 0.06)])
    add_curved_guard(m, -5.1, zc, 3.1, 0.46, 0.44, 0.52)
    write_shape("Shape_Greatsword_3", m)
    m = Mesh()
    zc = blade_loft(m, [(-12.8, 0.30, 0.26, 0.50), (-5.8, 0.38, 0.30, 0.42), (-4.8, 0.82, 0.28, 0.12), (6.6, 0.70, 0.22, 0.09), (13.2, 0.44, 0.15, 0.08), (16.4, 0.03, 0.04, 0.05)])
    add_curved_guard(m, -5.3, zc, 3.65, 0.48, 0.46, 0.68)
    write_shape("Shape_Greatsword_4", m)

    # ---- 7) MARTELO DE GUERRA (Warhammer) — 4 estagios ----
    m = Mesh()
    m.loft([oct_ring(-7.2, 0.0, 1.15, 0.95, 0.95), oct_ring(1.5, 0.0, 1.15, 1.35, 1.15), oct_ring(6.0, 0.0, 1.35, 2.6, 1.55)], True, True, True)
    write_shape("Shape_Warhammer_1", m)
    m = Mesh()
    m.loft([oct_ring(-9.2, 0.0, 1.05, 0.70, 0.70), oct_ring(5.6, 0.0, 1.05, 0.88, 0.85)], True, True, True)
    # Cabeca octogonal chanfrada em Y
    m.cylinder((4.2, -2.4, 1.35), (4.2, 4.2, 1.35), 1.65, segs=8, r1=1.85)
    write_shape("Shape_Warhammer_2", m)
    for stage_idx, spike_len in ((3, 4.4), (4, 6.2)):
        m = Mesh()
        m.loft([oct_ring(-10.4, 0.0, 1.05, 0.66, 0.66), oct_ring(6.2, 0.0, 1.05, 0.92, 0.88), oct_ring(7.8, 0.0, 1.05, 0.28, 0.28)], True, True, True)
        # Bloco octogonal pesado + colarinho frontal
        m.cylinder((4.2, -0.8, 1.45), (4.2, 4.6, 1.45), 1.75, segs=8, r1=1.95)
        m.cylinder((4.2, 4.5, 1.45), (4.2, 5.6, 1.45), 2.15, segs=8, r1=1.95)
        # Espigao traseiro conico afiado
        m.cylinder((4.2, -0.8, 1.40), (4.2, -0.8 - spike_len, 1.25), 1.35, segs=8, r1=0.18)
        if stage_idx == 4:
            m.sphere((-10.8, 0.0, 1.05), 0.88, 0.88, 0.88, rings=5, segs=10)
        write_shape(f"Shape_Warhammer_{stage_idx}", m)

    # ---- 8) BESTA (Crossbow) — 4 estagios ----
    def add_bow_arm(mesh, x_base, y_sign, zc, reach_y, sweep_x, thick):
        rings = []
        steps = 7
        for i in range(steps + 1):
            t = i / steps
            y = y_sign * (0.9 + t * reach_y)
            # Curva recurva graciosa para tras
            x = x_base - sweep_x * (t ** 1.65)
            r = thick * (1.0 - 0.58 * t)
            rz = thick * 0.62 * (1.0 - 0.52 * t)
            rings.append([
                (x + r, y, zc),
                (x, y, zc + rz),
                (x - r, y, zc),
                (x, y, zc - rz),
            ])
        mesh.loft(rings, True, True, True)

    m = Mesh()
    m.loft([oct_ring(-7.5, 0.0, 0.90, 1.35, 0.78), oct_ring(1.5, 0.0, 0.90, 1.25, 0.75), oct_ring(7.2, 0.0, 0.90, 2.2, 0.68)], True, True, True)
    write_shape("Shape_Crossbow_1", m)
    m = Mesh()
    m.loft([oct_ring(-8.8, 0.0, 0.90, 1.25, 0.82), oct_ring(-3.5, 0.0, 0.85, 0.95, 0.72), oct_ring(6.8, 0.0, 0.88, 1.05, 0.75)], True, True, True)
    add_bow_arm(m, 5.2, 1.0, 0.90, 4.6, 1.4, 0.85)
    add_bow_arm(m, 5.2, -1.0, 0.90, 4.6, 1.4, 0.85)
    write_shape("Shape_Crossbow_2", m)
    for stage_idx, reach, sweep in ((3, 6.2, 2.4), (4, 7.6, 3.6)):
        m = Mesh()
        m.loft([oct_ring(-10.2, 0.0, 1.05, 1.45, 0.95), oct_ring(-5.5, 0.0, 0.88, 0.92, 0.72), oct_ring(6.8, 0.0, 0.92, 1.15, 0.78)], True, True, True)
        add_bow_arm(m, 5.2, 1.0, 0.95, reach, sweep, 0.88)
        add_bow_arm(m, 5.2, -1.0, 0.95, reach, sweep, 0.88)
        # Estribo frontal em arco
        if stage_idx == 4:
            stirrup = []
            for i in range(9):
                ang = -math.pi * 0.5 + math.pi * i / 8.0
                sx = 6.8 + math.cos(ang) * 2.1
                sy = math.sin(ang) * 1.9
                stirrup.append([(sx + 0.22, sy, 0.85), (sx, sy, 1.08), (sx - 0.22, sy, 0.85), (sx, sy, 0.62)])
            m.loft(stirrup, False, True, True)
        write_shape(f"Shape_Crossbow_{stage_idx}", m)

    # ---- 54. ForgeBackWall.nif — Parede rustica de pedra + vigas de madeira do Skyrim fechando o fundo da oficina! ----
    bw_stone = Mesh()
    # Parede traseira principal (X in [-520, +520], Z in [0, 240], face frontal em Y = 0)
    gx, gz = 8, 3
    w_wall, h_wall = 1040.0, 240.0
    tw, th = w_wall / gx, h_wall / gz
    for ix in range(gx):
        for iz in range(gz):
            x0 = -w_wall * 0.5 + ix * tw
            x1 = x0 + tw
            z0 = iz * th
            z1 = z0 + th
            u0, u1 = x0 * 0.009, x1 * 0.009
            v0, v1 = z0 * 0.009, z1 * 0.009
            bw_stone.quad([(x0, 0.0, z0), (x1, 0.0, z0), (x1, 0.0, z1), (x0, 0.0, z1)],
                          [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], (0, -1, 0))
    # Rodape de pedra saliente
    bw_stone.box(0.0, -3.5, 11.0, 520.0, 3.5, 11.0, uv_scale=0.014)
    # Paredes laterais fechando a oficina em angulo aberto (-520 e +520)
    for side_x, nx in ((-510.0, 1.0), (510.0, -1.0)):
        if nx > 0:
            bw_stone.quad([(side_x, -260.0, 0.0), (side_x, 0.0, 0.0), (side_x, 0.0, 240.0), (side_x, -260.0, 240.0)],
                          [(0.0, 0.0), (2.3, 0.0), (2.3, 2.1), (0.0, 2.1)], (1, 0, 0))
        else:
            bw_stone.quad([(side_x, 0.0, 0.0), (side_x, -260.0, 0.0), (side_x, -260.0, 240.0), (side_x, 0.0, 240.0)],
                          [(0.0, 0.0), (2.3, 0.0), (2.3, 2.1), (0.0, 2.1)], (-1, 0, 0))

    bw_wood = Mesh()
    # Vigas horizontais e pilares verticais rusticos em madeira de Whiterun
    bw_wood.box(0.0, -4.5, 92.0, 520.0, 4.5, 5.5, uv_scale=0.015)
    bw_wood.box(0.0, -5.0, 178.0, 520.0, 5.0, 6.5, uv_scale=0.015)
    for px in (-420.0, -250.0, -90.0, 90.0, 250.0, 420.0):
        bw_wood.box(px, -5.5, 118.0, 7.5, 5.5, 118.0, uv_scale=0.015)
        # Mao-francesa diagonal no alto
        bw_wood.cylinder((px, -6.0, 148.0), (px + 26.0, -6.0, 174.0), 3.2, segs=8)
        bw_wood.cylinder((px, -6.0, 148.0), (px - 26.0, -6.0, 174.0), 3.2, segs=8)
    # Prateleira rústica de parede ao fundo com suportes
    bw_wood.box(-10.0, -11.0, 114.0, 130.0, 11.0, 2.6, uv_scale=0.025)
    for sx in (-105.0, -10.0, 85.0):
        bw_wood.box(sx, -8.5, 104.0, 3.0, 7.5, 9.0, uv_scale=0.03)

    write_nif("ForgeBackWall", [
        ("WallStone", bw_stone, SKY_STONE, STONE_S),
        ("WallBeams", bw_wood, SKY_WOOD, WOOD_S),
    ])

    # ---- 55-56. ForgeCrucible.nif + ForgeCrucibleMolten.nif — Cadinho de Fundicao com BICO LATERAL (-X) e cabo horizontal (-Y)! ----
    cruc_body = Mesh()
    # Corpo conico de cadinho refratario/ferro
    cruc_body.lathe([
        (3.4, 0.0), (4.6, 5.8), (5.0, 7.2), (4.2, 7.2), (3.8, 1.4), (0.01, 1.4)
    ], segs=22, urep=3.0, vrep=1.0)
    # Bico de vazamento LATERAL (-X local): ao girar o cabo horizontal (-Y) em torno de Y, despeja DE LADO sem erguer o cabo pro teto!
    cruc_body.box(-5.1, 0.0, 6.45, 1.45, 1.15, 0.85, uv_scale=0.12)
    # Aro de ferro e cabo longo HORIZONTAL (-Y) para segurar sem queimar
    cruc_iron = Mesh()
    cruc_iron.cylinder((0.0, 0.0, 4.4), (0.0, 0.0, 5.3), 4.78, segs=22, caps=False, r1=4.85)
    cruc_iron.cylinder((0.0, -4.5, 5.0), (0.0, -19.5, 5.3), 0.52, segs=10, r1=0.44)
    cruc_iron.sphere((0.0, -19.8, 5.3), 0.78, 0.78, 0.78, rings=5, segs=10)
    write_nif("ForgeCrucible", [
        ("CruciblePot", cruc_body, SKY_STONE, STONE_S),
        ("CrucibleHandle", cruc_iron, SKY_IRON, IRON_S),
    ])

    cruc_molten = Mesh()
    cruc_molten.cylinder((0.0, 0.0, 5.1), (0.0, 0.0, 6.1), 4.15, segs=20, r1=4.22)
    write_nif("ForgeCrucibleMolten", [("MoltenPool", cruc_molten, SKY_IRON, STEEL_S)])

    # ---- 57-59. Preenchimento de metal liquido/solidificando recortado no contorno exato das 3 cavidades esculpidas ----
    mf_armor = build_molten_grid(
        68, 64, ma_hx - 0.5, ma_hy - 0.5,
        lambda x, y, zl: (armor_cavity_depth(x, y) > 0.52, zl - 0.14 * (1.0 - _smoothstep(0.52, 1.35, armor_cavity_depth(x, y)))),
        ma_top - 0.48,
    )
    write_nif("ForgeMoltenFill_Armor", [("MoltenArmor", mf_armor, SKY_IRON, STEEL_S)])

    for mf_name, cav_fn in (
        ("ForgeMoltenFill_Helmet", helmet_cavity_depth),
        ("ForgeMoltenFill_Boots", boots_cavity_depth),
        ("ForgeMoltenFill_Gauntlets", gauntlets_cavity_depth),
    ):
        mf_part = build_molten_grid(
            68, 64, ma_hx - 0.5, ma_hy - 0.5,
            lambda x, y, zl, fn=cav_fn: (fn(x, y) > 0.52, zl - 0.14 * (1.0 - _smoothstep(0.52, 1.35, fn(x, y)))),
            ma_top - 0.48,
        )
        write_nif(mf_name, [(mf_name, mf_part, SKY_IRON, STEEL_S)])

    mf_shield = build_molten_grid(
        62, 62, ms_rad - 0.5, ms_rad - 0.5,
        lambda x, y, zl: (shield_cavity_depth(x, y, math.hypot(x, y)) > 0.52, zl + 0.24 * _clamp(1.0 - (math.hypot(x, y) / 2.75) ** 2, 0.0, 1.0)),
        ms_top - 0.45,
    )
    write_nif("ForgeMoltenFill_Shield", [("MoltenShield", mf_shield, SKY_IRON, STEEL_S)])

    mf_kit = build_molten_grid(
        70, 48, mk_hx - 0.5, mk_hy - 0.5,
        lambda x, y, zl: (kit_cavity_depth(x, y) > 0.45, zl - 0.12 * (1.0 - _smoothstep(0.45, 1.2, kit_cavity_depth(x, y)))),
        mk_top - 0.45,
    )
    write_nif("ForgeMoltenFill_Kit", [("MoltenKit", mf_kit, SKY_IRON, STEEL_S)])

    # ---- 60..71. Shapes progressivos (1..6) para Armadura e Escudo (+ 1..4 Kit) ----
    # Helper para placa de armadura esculpida 100% SUAVE (casca metalica fina e oca por baixo — ZERO bloco grosso!)
    def build_cuirass_stage(stage_idx):
        t = (stage_idx - 1) / 5.0  # 0.0 (bruto fundido) -> 1.0 (peitoral finalizado)
        hx = 7.6 + 0.9 * t
        hy = 8.4 + 0.9 * t
        dome = 0.40 + 1.15 * t
        wall = 0.28 - 0.14 * t  # 0.28 bruto -> 0.14 chapa forjada fina (~3-4mm visuais!)

        # Contorno anatomico suave em pe (+Y = gola/ombros, -Y = cintura/saia, +-X = laterais)
        # Metade direita (do centro da gola ate o centro da base), depois espelhada perfeitamente
        half_pts = [
            (0.00,              hy * (0.68 - 0.06 * t)),  # fundo da gola
            (hx * 0.16,         hy * (0.71 - 0.04 * t)),  # curva interna da gola
            (hx * 0.27,         hy * 0.84),               # subida do ombro
            (hx * 0.35,         hy * 0.97),               # topo interno da alca de ombro
            (hx * 0.50,         hy * 1.00),               # centro da alca de ombro
            (hx * 0.66,         hy * 0.96),               # topo externo do ombro
            (hx * 0.77,         hy * 0.86),               # canto arredondado do ombro
            (hx * (0.76 - 0.05 * t), hy * 0.68),          # curva concava da cava do braco
            (hx * (0.81 - 0.04 * t), hy * 0.48),          # parte inferior da cava
            (hx * 0.95,         hy * 0.28),               # lateral larga do peitoral
            (hx * 0.98,         hy * 0.06),               # lateral media
            (hx * (0.91 - 0.04 * t), -hy * 0.18),         # cintura alta (onde encaixam as fivelas!)
            (hx * (0.82 - 0.06 * t), -hy * 0.44),         # cintura afinada
            (hx * (0.77 - 0.06 * t), -hy * 0.68),         # lateral da saia/fauld
            (hx * (0.64 - 0.05 * t), -hy * 0.86),         # curva inferior lateral
            (hx * 0.38,         -hy * 0.96),              # arco inferior
            (hx * 0.16,         -hy * 0.99),
            (0.00,              -hy * 1.00),              # centro inferior
        ]
        # Monta contorno fechado completo (horario)
        ctrl = list(half_pts)
        for px, py in reversed(half_pts[1:-1]):
            ctrl.append((-px, py))

        # Subdivisao Chaikin 3x para contorno C2 ultra-suave (ZERO cantos retos / 90 graus!)
        pts = ctrl
        for _ in range(3):
            nxt = []
            n = len(pts)
            for i in range(n):
                x0, y0 = pts[i]
                x1, y1 = pts[(i + 1) % n]
                nxt.append((0.75 * x0 + 0.25 * x1, 0.75 * y0 + 0.25 * y1))
                nxt.append((0.25 * x0 + 0.75 * x1, 0.25 * y0 + 0.75 * y1))
            pts = nxt

        # Reamostra exatamente N_ANG pontos equidistantes ao longo do perimetro suave
        n_ang = 96
        cum = [0.0]
        for i in range(len(pts)):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % len(pts)]
            cum.append(cum[-1] + math.hypot(x1 - x0, y1 - y0))
        total_len = cum[-1]
        border = []
        seg = 0
        for k in range(n_ang):
            target = (k / n_ang) * total_len
            while seg < len(pts) - 1 and cum[seg + 1] < target:
                seg += 1
            s0, s1 = cum[seg], cum[seg + 1]
            f = (target - s0) / max(1e-9, s1 - s0)
            x0, y0 = pts[seg]
            x1, y1 = pts[(seg + 1) % len(pts)]
            border.append((x0 + (x1 - x0) * f, y0 + (y1 - y0) * f))

        # Centro radial bem no interior do nucleo estrelado da silhueta
        cx, cy = 0.0, -0.35
        n_rad = 16

        def surface_z(x, y, rf):
            # rf = 0 no centro .. 1 na borda externa
            xn = x / hx
            yn = y / hy
            edge_in = max(0.0, 1.0 - rf)
            # Domo anatomico suave (casca fina acompanha o relevo por cima e por baixo)
            chest_arc = max(0.0, 1.0 - xn * xn * 0.92) * max(0.0, 1.0 - ((yn - 0.04) * 0.90) ** 2)
            # Crista central do esterno nos estagios 2..6
            keel = (0.06 + 0.26 * t) * math.exp(-((x / (1.30 - 0.30 * t)) ** 2)) * _smoothstep(-0.78, 0.25, yn) * _smoothstep(0.75, 0.25, yn)
            # Relevo suave peitoral e costelas nos estagios avancados
            pec_l = math.exp(-(((x + 2.55) / 2.25) ** 2 + ((y - 1.55) / 1.95) ** 2))
            pec_r = math.exp(-(((x - 2.55) / 2.25) ** 2 + ((y - 1.55) / 1.95) ** 2))
            pecs = 0.18 * t * (pec_l + pec_r) * _smoothstep(0.98, 0.65, rf)
            ribs = 0.05 * t * math.sin(y * 1.25) * _smoothstep(0.08, -0.25, yn) * _smoothstep(-0.85, -0.45, yn) * max(0.0, 1.0 - xn * xn * 1.5)
            # Borda dobrada (rolled rim) fina e elegante acompanhando o contorno suave
            rim = (0.085 * _smoothstep(0.30, 1.0, t)) * math.exp(-(((rf - 0.94) / 0.042) ** 2))

            shell_z = dome * (0.14 + 0.86 * chest_arc) * (0.08 + 0.92 * math.sqrt(max(0.0, edge_in)))
            # Chanfro arredondado bem fino na extremidade externa (rf -> 1.0)
            tip_taper = math.sqrt(max(0.0, 1.0 - max(0.0, (rf - 0.93) / 0.07) ** 2))
            edge_wall = wall * (0.55 + 0.45 * tip_taper)
            zt = shell_z + edge_wall + keel + pecs + ribs + rim
            # Face inferior acompanha a curvatura da casca (armadura oca e leve de verdade!)
            zb = max(0.0, shell_z + (keel + pecs) * 0.55)
            return zt, zb

        # Amostra posicoes (r = 0..n_rad) para topo e base
        top_pos = [[None] * n_ang for _ in range(n_rad + 1)]
        bot_pos = [[None] * n_ang for _ in range(n_rad + 1)]
        for ir in range(n_rad + 1):
            # Espacamento suave com mais detalhe perto da borda arredondada
            u = ir / n_rad
            rf = u if u < 0.85 else (0.85 + 0.15 * math.sin(((u - 0.85) / 0.15) * math.pi * 0.5))
            for ia in range(n_ang):
                bx, by = border[ia]
                x = cx + (bx - cx) * rf
                y = cy + (by - cy) * rf
                zt, zb = surface_z(x, y, rf)
                top_pos[ir][ia] = (x, y, zt)
                bot_pos[ir][ia] = (x, y, zb)

        m = Mesh()

        # Vertices do topo com normais suaves calculadas por diferenca finita radial + tangencial
        top_v = [[-1] * n_ang for _ in range(n_rad + 1)]
        z_center_t, z_center_b = surface_z(cx, cy, 0.0)
        c_top = m.v((cx, cy, z_center_t), (0.5, 0.5), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
        c_bot = m.v((cx, cy, z_center_b), (0.5, 0.5), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))

        for ir in range(1, n_rad + 1):
            for ia in range(n_ang):
                p = top_pos[ir][ia]
                p_prev_a = top_pos[ir][(ia - 1) % n_ang]
                p_next_a = top_pos[ir][(ia + 1) % n_ang]
                p_in = top_pos[ir - 1][ia]
                p_out = top_pos[min(n_rad, ir + 1)][ia]
                da = sub(p_next_a, p_prev_a)
                dr = sub(p_out, p_in)
                # Como border e horario, dr x da aponta para +Z!
                nrm = norm(cross(dr, da))
                if nrm[2] < 0.0:
                    nrm = (-nrm[0], -nrm[1], -nrm[2])
                uv = (p[0] * 0.075 + 0.5, p[1] * 0.075 + 0.5)
                top_v[ir][ia] = m.v(p, uv, nrm, (1.0, 0.0, 0.0))

        # Vertices da base
        bot_v = [[-1] * n_ang for _ in range(n_rad + 1)]
        for ir in range(1, n_rad + 1):
            for ia in range(n_ang):
                p = bot_pos[ir][ia]
                uv = (p[0] * 0.075 + 0.5, p[1] * 0.075 + 0.5)
                bot_v[ir][ia] = m.v(p, uv, (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))

        # Triangulos do disco central (ir=0 -> ir=1) — border horario -> (c, next, cur) aponta +Z
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            m.I += [c_top, top_v[1][ia2], top_v[1][ia]]
            m.I += [c_bot, bot_v[1][ia], bot_v[1][ia2]]

        # Aneis radiais (ir=1..n_rad)
        for ir in range(1, n_rad):
            for ia in range(n_ang):
                ia2 = (ia + 1) % n_ang
                a, b = top_v[ir][ia], top_v[ir][ia2]
                c, d = top_v[ir + 1][ia2], top_v[ir + 1][ia]
                m.I += [a, b, c, a, c, d]

                ba, bb = bot_v[ir][ia], bot_v[ir][ia2]
                bc, bd = bot_v[ir + 1][ia2], bot_v[ir + 1][ia]
                m.I += [ba, bc, bb, ba, bd, bc]

        # Borda lateral continua e suave fechando topo <-> base ao longo dos 96 segmentos (normal para fora!)
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            pt0, pt1 = top_pos[n_rad][ia], top_pos[n_rad][ia2]
            pb0, pb1 = bot_pos[n_rad][ia], bot_pos[n_rad][ia2]
            m.quad([pb1, pb0, pt0, pt1], [(0.0, 0.0), (0.08, 0.0), (0.08, 0.08), (0.0, 0.08)])

        return m

    for stage_idx in range(1, 7):
        write_shape(f"Shape_Armor_{stage_idx}", build_cuirass_stage(stage_idx))

    def append_smooth_shell(m, ctrl_pts, cx, cy, surface_z_fn, n_ang=88, n_rad=14, x_off=0.0):
        """Gera casca metalica fina e oca por baixo com contorno C2 Chaikin (zero cantos 90 graus)."""
        pts = list(ctrl_pts)
        for _ in range(3):
            nxt = []
            n = len(pts)
            for i in range(n):
                x0, y0 = pts[i]
                x1, y1 = pts[(i + 1) % n]
                nxt.append((0.75 * x0 + 0.25 * x1, 0.75 * y0 + 0.25 * y1))
                nxt.append((0.25 * x0 + 0.75 * x1, 0.25 * y0 + 0.75 * y1))
            pts = nxt

        # Garante orientacao horaria (area assinada negativa) para normais +Z consistentes
        area2 = 0.0
        for i in range(len(pts)):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % len(pts)]
            area2 += x0 * y1 - x1 * y0
        if area2 > 0.0:
            pts.reverse()

        cum = [0.0]
        for i in range(len(pts)):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % len(pts)]
            cum.append(cum[-1] + math.hypot(x1 - x0, y1 - y0))
        total_len = cum[-1]
        border = []
        seg = 0
        for k in range(n_ang):
            target = (k / n_ang) * total_len
            while seg < len(pts) - 1 and cum[seg + 1] < target:
                seg += 1
            s0, s1 = cum[seg], cum[seg + 1]
            f = (target - s0) / max(1e-9, s1 - s0)
            x0, y0 = pts[seg]
            x1, y1 = pts[(seg + 1) % len(pts)]
            border.append((x0 + (x1 - x0) * f, y0 + (y1 - y0) * f))

        top_pos = [[None] * n_ang for _ in range(n_rad + 1)]
        bot_pos = [[None] * n_ang for _ in range(n_rad + 1)]
        for ir in range(n_rad + 1):
            u = ir / n_rad
            rf = u if u < 0.85 else (0.85 + 0.15 * math.sin(((u - 0.85) / 0.15) * math.pi * 0.5))
            for ia in range(n_ang):
                bx, by = border[ia]
                lx = cx + (bx - cx) * rf
                ly = cy + (by - cy) * rf
                zt, zb = surface_z_fn(lx, ly, rf)
                top_pos[ir][ia] = (lx + x_off, ly, zt)
                bot_pos[ir][ia] = (lx + x_off, ly, zb)

        top_v = [[-1] * n_ang for _ in range(n_rad + 1)]
        z_ct, z_cb = surface_z_fn(cx, cy, 0.0)
        c_top = m.v((cx + x_off, cy, z_ct), (0.5, 0.5), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
        c_bot = m.v((cx + x_off, cy, z_cb), (0.5, 0.5), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))
        for ir in range(1, n_rad + 1):
            for ia in range(n_ang):
                p = top_pos[ir][ia]
                p_pa = top_pos[ir][(ia - 1) % n_ang]
                p_na = top_pos[ir][(ia + 1) % n_ang]
                p_in = top_pos[ir - 1][ia]
                p_out = top_pos[min(n_rad, ir + 1)][ia]
                da = sub(p_na, p_pa)
                dr = sub(p_out, p_in)
                nrm = norm(cross(dr, da))
                if nrm[2] < 0.0:
                    nrm = (-nrm[0], -nrm[1], -nrm[2])
                top_v[ir][ia] = m.v(p, (p[0] * 0.075 + 0.5, p[1] * 0.075 + 0.5), nrm, (1.0, 0.0, 0.0))
        bot_v = [[-1] * n_ang for _ in range(n_rad + 1)]
        for ir in range(1, n_rad + 1):
            for ia in range(n_ang):
                p = bot_pos[ir][ia]
                bot_v[ir][ia] = m.v(p, (p[0] * 0.075 + 0.5, p[1] * 0.075 + 0.5), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            m.I += [c_top, top_v[1][ia2], top_v[1][ia]]
            m.I += [c_bot, bot_v[1][ia], bot_v[1][ia2]]
        for ir in range(1, n_rad):
            for ia in range(n_ang):
                ia2 = (ia + 1) % n_ang
                a, b = top_v[ir][ia], top_v[ir][ia2]
                c, d = top_v[ir + 1][ia2], top_v[ir + 1][ia]
                m.I += [a, b, c, a, c, d]
                ba, bb = bot_v[ir][ia], bot_v[ir][ia2]
                bc, bd = bot_v[ir + 1][ia2], bot_v[ir + 1][ia]
                m.I += [ba, bc, bb, ba, bd, bc]
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            pt0, pt1 = top_pos[n_rad][ia], top_pos[n_rad][ia2]
            pb0, pb1 = bot_pos[n_rad][ia], bot_pos[n_rad][ia2]
            m.quad([pb1, pb0, pt0, pt1], [(0.0, 0.0), (0.08, 0.0), (0.08, 0.08), (0.0, 0.08)])

    # CAPACETE / ELMO UNIVERSAL (6 estagios progressivos: disco calota -> cupula hemisferica 3D redonda com faixa de reforco, crista sagital e aba frontal suave!)
    def build_helmet_stage(stage_idx):
        t = (stage_idx - 1) / 5.0  # 0.0 (calota fundida) -> 1.0 (capacete 3D redondo completo!)
        rx_base = 6.9 - 0.35 * t   # raio X (vai fechando levemente ao subir a cupula!)
        ry_base = 7.2 - 0.15 * t   # raio Y (levemente ovalado como uma cabeca real: frente -Y, nuca +Y)
        h_dome = 1.45 + 5.75 * (t ** 0.85)  # 1.45 (calota rasa) -> 7.20 (capacete 3D redondo alto!)
        wall = 0.34 - 0.12 * t     # parede metalica fina e oca por dentro!

        n_ang = 72
        n_lat = 20

        # Malha polar 3D fechada (superficie externa + interna oca + borda inferior arredondada)
        def eval_helm(lat_u, ang, is_inner):
            # lat_u: 0.0 (topo da coroa) -> 1.0 (borda inferior da saia do capacete)
            # ang: 0..2*pi (cos=X, sin=Y; -Y e a frente do rosto, +Y e a nuca)
            ca = math.cos(ang)
            sa = math.sin(ang)
            # Curva de perfil de um capacete medieval universal (Spangenhelm / Sallet redondo):
            # 0..0.72: cupula hemisferica; 0.72..1.0: parede descendo com leve abertura/flange inferior
            phi = lat_u * (math.pi * 0.50)
            rad_prof = math.sin(phi)
            z_prof = math.cos(phi)

            # Leve alongamento de saia na nuca (+Y) e recorte sutil na frente dos olhos (-Y) nos estagios finais
            front_mask = max(0.0, -sa)  # 1 na frente (-Y), 0 nas laterais/nuca
            back_mask = max(0.0, sa)    # 1 na nuca (+Y)
            skirt_drop = t * (0.55 * back_mask - 0.42 * (front_mask ** 2.2)) * (lat_u ** 2.2)
            # Sutil flare (aba) na borda inferior do capacete pronto
            flange = 0.32 * t * _smoothstep(0.78, 1.0, lat_u) * (0.65 + 0.35 * back_mask)
            # Pequeno protetor nasal delicado saindo na frente inferior (-Y, X~0) sem criar vinco na cupula!
            nasal_ang = math.exp(-((ca / 0.14) ** 2)) * _smoothstep(0.55, 0.95, front_mask)
            nasal_drop = -0.68 * t * nasal_ang * _smoothstep(0.84, 1.0, lat_u)
            nasal_out = 0.28 * t * nasal_ang * _smoothstep(0.82, 1.0, lat_u)

            # Relevo metalico de Spangenhelm: faixa horizontal inferior (browband) + tira central sagital + aro superior
            browband = (0.14 + 0.18 * t) * math.exp(-(((lat_u - 0.86) / 0.055) ** 2))
            sagittal = (0.08 + 0.20 * t) * math.exp(-((ca / 0.11) ** 2)) * _smoothstep(0.95, 0.78, lat_u)
            crossband = 0.11 * t * math.exp(-((sa / 0.10) ** 2)) * _smoothstep(0.92, 0.75, lat_u)
            rim_roll = 0.12 * t * math.exp(-(((lat_u - 0.985) / 0.025) ** 2))
            relief = 0.0 if is_inner else (browband + sagittal + crossband + rim_roll + nasal_out)

            # Espessura real da casca (inner recua para dentro ao longo da normal radial)
            dr = (-wall * 0.92) if is_inner else 0.0
            dz = (-wall * 0.85 * z_prof) if is_inner else 0.0

            rx = max(0.02, rx_base * rad_prof + flange + relief + dr)
            ry = max(0.02, ry_base * rad_prof + flange + relief + dr)
            x = rx * ca
            y = ry * sa
            z = max(0.0, h_dome * z_prof + skirt_drop + nasal_drop + dz + (0.45 if not is_inner else 0.45))
            # Mantem base apoiada no z=0 na borda (sem buraco nem afundar)
            if lat_u >= 0.999:
                z = max(0.0, 0.45 + skirt_drop + nasal_drop)
            return (x, y, z)

        m = Mesh()
        # Amostra anéis externos e internos
        ext_pos = [[None] * n_ang for _ in range(n_lat + 1)]
        inn_pos = [[None] * n_ang for _ in range(n_lat + 1)]
        for il in range(n_lat + 1):
            lu = il / n_lat
            for ia in range(n_ang):
                ang = (2.0 * math.pi * ia) / n_ang
                ext_pos[il][ia] = eval_helm(lu, ang, False)
                inn_pos[il][ia] = eval_helm(lu, ang, True)

        # Polo superior (coroa do capacete)
        p_top_e = eval_helm(0.0, 0.0, False)
        p_top_i = eval_helm(0.0, 0.0, True)
        v_top_e = m.v(p_top_e, (0.5, 0.5), (0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
        v_top_i = m.v(p_top_i, (0.5, 0.5), (0.0, 0.0, -1.0), (1.0, 0.0, 0.0))

        ext_v = [[-1] * n_ang for _ in range(n_lat + 1)]
        inn_v = [[-1] * n_ang for _ in range(n_lat + 1)]
        for il in range(1, n_lat + 1):
            for ia in range(n_ang):
                p = ext_pos[il][ia]
                pa = ext_pos[il][(ia - 1) % n_ang]
                pb = ext_pos[il][(ia + 1) % n_ang]
                pu = ext_pos[il - 1][ia]
                pd = ext_pos[min(n_lat, il + 1)][ia]
                da = sub(pb, pa)
                dl = sub(pd, pu)
                # ang cresce anti-horario (+X -> +Y), dl desce -> da x dl aponta PARA FORA!
                nrm = norm(cross(da, dl))
                if nrm[0] * p[0] + nrm[1] * p[1] + nrm[2] * p[2] < 0.0:
                    nrm = (-nrm[0], -nrm[1], -nrm[2])
                uv = (ia / float(n_ang) * 2.0, il / float(n_lat))
                ext_v[il][ia] = m.v(p, uv, nrm, (1.0, 0.0, 0.0))

                pi = inn_pos[il][ia]
                nrm_i = (-nrm[0], -nrm[1], -nrm[2])
                inn_v[il][ia] = m.v(pi, uv, nrm_i, (1.0, 0.0, 0.0))

        # Triangulos da coroa (il=0 -> il=1)
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            m.I += [v_top_e, ext_v[1][ia], ext_v[1][ia2]]
            m.I += [v_top_i, inn_v[1][ia2], inn_v[1][ia]]

        # Faixas de latitude da cupula externa e interna
        for il in range(1, n_lat):
            for ia in range(n_ang):
                ia2 = (ia + 1) % n_ang
                a, b = ext_v[il][ia], ext_v[il][ia2]
                c, d = ext_v[il + 1][ia2], ext_v[il + 1][ia]
                m.I += [a, d, c, a, c, b]

                ia_, ib_ = inn_v[il][ia], inn_v[il][ia2]
                ic_, id_ = inn_v[il + 1][ia2], inn_v[il + 1][ia]
                m.I += [ia_, ic_, id_, ia_, ib_, ic_]

        # Borda inferior fechada ligando casca externa <-> interna
        for ia in range(n_ang):
            ia2 = (ia + 1) % n_ang
            pe0, pe1 = ext_pos[n_lat][ia], ext_pos[n_lat][ia2]
            pi0, pi1 = inn_pos[n_lat][ia], inn_pos[n_lat][ia2]
            m.quad([pe0, pi0, pi1, pe1], [(0.0, 0.0), (0.08, 0.0), (0.08, 0.08), (0.0, 0.08)], (0.0, 0.0, -1.0))

        return m

    for stage_idx in range(1, 7):
        write_shape(f"Shape_Helmet_{stage_idx}", build_helmet_stage(stage_idx))

    # BOTAS / GREVAS (6 estagios progressivos: par espelhado com joelheira, caneleira curva e biqueira blindada!)
    def build_boots_stage(stage_idx):
        t = (stage_idx - 1) / 5.0
        hx = 3.25 + 0.30 * t
        hy = 7.7 + 0.7 * t
        dome = 0.45 + 1.25 * t
        wall = 0.26 - 0.12 * t

        # Contorno de uma bota direita (+X = lado externo com leve curvatura da biqueira, +Y = joelheira, -Y = biqueira)
        boot_pts_r = [
            (0.00,               hy * 1.00),              # topo da joelheira
            (hx * 0.58,          hy * 0.94),
            (hx * 0.88,          hy * 0.72),
            (hx * 0.94,          hy * 0.38),              # lateral externa da caneleira
            (hx * (0.82 - 0.06 * t),  hy * 0.02),
            (hx * (0.72 - 0.08 * t), -hy * 0.32),         # tornozelo acinturado
            (hx * (0.98 + 0.06 * t), -hy * 0.62),         # peito do pe alargado para fora
            (hx * 1.04,         -hy * 0.86),              # canto externo da biqueira
            (hx * 0.52,         -hy * 0.99),
            (0.00,              -hy * 1.00),              # ponta da biqueira
            (-hx * 0.58,        -hy * 0.95),
            (-hx * 0.84,        -hy * 0.72),              # lado interno do pe
            (-hx * (0.70 - 0.06 * t), -hy * 0.32),        # tornozelo interno
            (-hx * (0.80 - 0.04 * t),  hy * 0.04),
            (-hx * 0.90,         hy * 0.42),
            (-hx * 0.82,         hy * 0.74),
            (-hx * 0.54,         hy * 0.94),
        ]
        boot_pts_l = [(-px, py) for (px, py) in boot_pts_r]

        def make_boot_surf(sign_x):
            def surf_z(x, y, rf):
                xn = x / hx
                yn = y / hy
                edge_in = max(0.0, 1.0 - rf)
                arc = max(0.0, 1.0 - (xn * 0.92) ** 2) * max(0.0, 1.0 - (yn * 0.86) ** 2)
                keel = (0.06 + 0.30 * t) * math.exp(-((x / (0.72 - 0.16 * t)) ** 2)) * _smoothstep(-0.85, -0.35, yn) * _smoothstep(0.85, 0.35, yn)
                knee = 0.24 * t * math.exp(-(((x) / 1.8) ** 2 + ((y - hy * 0.66) / 1.7) ** 2))
                ankle_fold = 0.14 * t * math.exp(-(((yn + 0.32) / 0.08) ** 2)) * _smoothstep(0.95, 0.55, rf)
                toe_cap = 0.22 * t * math.exp(-(((x - sign_x * 0.4) / 2.2) ** 2 + ((y + hy * 0.74) / 1.8) ** 2))
                rim = (0.075 * _smoothstep(0.30, 1.0, t)) * math.exp(-(((rf - 0.94) / 0.045) ** 2))
                shell_z = dome * (0.16 + 0.84 * arc) * (0.10 + 0.90 * math.sqrt(max(0.0, edge_in)))
                tip_taper = math.sqrt(max(0.0, 1.0 - max(0.0, (rf - 0.93) / 0.07) ** 2))
                edge_wall = wall * (0.55 + 0.45 * tip_taper)
                zt = shell_z + edge_wall + keel + knee + ankle_fold + toe_cap + rim
                zb = max(0.0, shell_z + (keel + knee + toe_cap) * 0.50)
                return zt, zb
            return surf_z

        m = Mesh()
        append_smooth_shell(m, boot_pts_l, 0.0, 0.1, make_boot_surf(-1.0), n_ang=76, n_rad=13, x_off=-4.65)
        append_smooth_shell(m, boot_pts_r, 0.0, 0.1, make_boot_surf(+1.0), n_ang=76, n_rad=13, x_off=+4.65)
        return m

    for stage_idx in range(1, 7):
        write_shape(f"Shape_Boots_{stage_idx}", build_boots_stage(stage_idx))

    # MANOPLAS / BRACADEIRAS (6 estagios progressivos: par espelhado com canhao de antebraco, dorso, polegar e nos dos dedos!)
    def build_gauntlets_stage(stage_idx):
        t = (stage_idx - 1) / 5.0
        hx = 3.25 + 0.30 * t
        hy = 7.7 + 0.7 * t
        dome = 0.42 + 1.12 * t
        wall = 0.25 - 0.12 * t

        # Manopla direita (+Y = dedos articulados, -X = polegar interno, -Y = canhao largo do antebraco)
        gaunt_pts_r = [
            (hx * 0.12,          hy * 1.00),              # ponta dos dedos
            (hx * 0.62,          hy * 0.92),
            (hx * 0.84,          hy * 0.68),              # lateral externa dos dedos
            (hx * 0.88,          hy * 0.34),              # no dos dedos externo
            (hx * 0.82,          hy * 0.02),              # dorso da mao
            (hx * (0.72 - 0.06 * t), -hy * 0.24),         # pulso acinturado
            (hx * 0.94,         -hy * 0.58),              # abertura do canhao do antebraco
            (hx * 1.02,         -hy * 0.88),              # ponta inferior do canhao
            (hx * 0.55,         -hy * 0.99),
            (0.00,              -hy * 1.00),
            (-hx * 0.58,        -hy * 0.97),
            (-hx * 0.96,        -hy * 0.84),
            (-hx * 0.88,        -hy * 0.52),
            (-hx * (0.70 - 0.06 * t), -hy * 0.22),        # pulso interno
            (-hx * 0.82,         hy * 0.06),              # base do polegar
            (-hx * (1.06 + 0.08 * t), hy * 0.28),         # aba protetora do polegar
            (-hx * 0.96,         hy * 0.48),
            (-hx * 0.70,         hy * 0.44),              # curva entre polegar e indicador
            (-hx * 0.68,         hy * 0.74),
            (-hx * 0.38,         hy * 0.94),
        ]
        gaunt_pts_l = [(-px, py) for (px, py) in gaunt_pts_r]

        def make_gaunt_surf():
            def surf_z(x, y, rf):
                xn = x / hx
                yn = y / hy
                edge_in = max(0.0, 1.0 - rf)
                arc = max(0.0, 1.0 - (xn * 0.90) ** 2) * max(0.0, 1.0 - (yn * 0.86) ** 2)
                # Barra dos nos dos dedos (knuckle ridge) + laminas articuladas nos dedos e no canhao
                knuckle = (0.08 + 0.28 * t) * math.exp(-(((yn - 0.36) / 0.09) ** 2)) * _smoothstep(0.96, 0.50, rf)
                finger_lames = 0.08 * t * math.sin(yn * 26.0) * _smoothstep(0.40, 0.56, yn) * _smoothstep(0.95, 0.78, yn) * _smoothstep(0.95, 0.55, rf)
                cuff_keel = (0.06 + 0.24 * t) * math.exp(-((x / (0.85 - 0.18 * t)) ** 2)) * _smoothstep(-0.90, -0.50, yn) * _smoothstep(-0.10, -0.35, yn)
                wrist_band = 0.12 * t * math.exp(-(((yn + 0.22) / 0.07) ** 2)) * _smoothstep(0.95, 0.55, rf)
                rim = (0.075 * _smoothstep(0.30, 1.0, t)) * math.exp(-(((rf - 0.94) / 0.045) ** 2))
                shell_z = dome * (0.16 + 0.84 * arc) * (0.10 + 0.90 * math.sqrt(max(0.0, edge_in)))
                tip_taper = math.sqrt(max(0.0, 1.0 - max(0.0, (rf - 0.93) / 0.07) ** 2))
                edge_wall = wall * (0.55 + 0.45 * tip_taper)
                zt = shell_z + edge_wall + knuckle + finger_lames + cuff_keel + wrist_band + rim
                zb = max(0.0, shell_z + (knuckle + cuff_keel) * 0.45)
                return zt, zb
            return surf_z

        m = Mesh()
        append_smooth_shell(m, gaunt_pts_l, 0.0, -0.05, make_gaunt_surf(), n_ang=76, n_rad=13, x_off=-4.75)
        append_smooth_shell(m, gaunt_pts_r, 0.0, -0.05, make_gaunt_surf(), n_ang=76, n_rad=13, x_off=+4.75)
        return m

    for stage_idx in range(1, 7):
        write_shape(f"Shape_Gauntlets_{stage_idx}", build_gauntlets_stage(stage_idx))

    # ESCUDO (6 estagios progressivos: disco bruto -> domo -> borda reforcada -> nervuras radiais, SEM bolinhas prematuras!)
    shield_specs = (
        (1, 6.6, 0.35, 1.15, False, False),
        (2, 7.1, 0.58, 1.48, False, False),
        (3, 7.6, 0.82, 1.78, True,  False),
        (4, 8.0, 1.04, 2.02, True,  False),
        (5, 8.3, 1.20, 2.20, True,  True),
        (6, 8.6, 1.35, 2.35, True,  True),
    )
    for stage_idx, rad, dome, boss_r, has_rim, has_ribs in shield_specs:
        m = Mesh()
        m.lathe([
            (0.01, 0.25 + dome), (rad * 0.35, 0.35 + dome * 0.85), (rad * 0.72, 0.32 + dome * 0.45),
            (rad, 0.30), (rad, 0.0), (rad * 0.72, 0.05 + dome * 0.25), (0.01, 0.05 + dome * 0.65)
        ], segs=32, urep=4.0, vrep=1.0)
        # Umbo central
        m.sphere((0.0, 0.0, 0.32 + dome), boss_r, boss_r, boss_r * 0.55, rings=7, segs=16)
        # Borda reforcada a partir do estagio 3
        if has_rim:
            rim_h = 0.52 + 0.14 * ((stage_idx - 3) / 3.0)
            m.lathe([(rad + 0.30, 0.0), (rad + 0.30, rim_h), (rad - 0.55, rim_h), (rad - 0.55, 0.0)], segs=32)
        if has_ribs:
            rib_r = 0.28 if stage_idx == 5 else 0.34
            for k in range(4):
                ang = k * math.pi * 0.5
                ca, sa = math.cos(ang), math.sin(ang)
                m.cylinder((ca * boss_r * 0.88, sa * boss_r * 0.88, 0.40 + dome * 0.76),
                           (ca * (rad - 0.35), sa * (rad - 0.35), 0.40), rib_r, segs=8, r1=rib_r * 0.82)
        write_shape(f"Shape_Shield_{stage_idx}", m)

    # KIT DE FERRAMENTAS / MANUTENCAO (Peca dupla forjada: cabeca de martelo/cinzel + lima/enxo)
    for stage_idx in (1, 2, 3, 4):
        m = Mesh()
        # Barra de ferramenta principal afinando em cinzel/chave
        m.loft([
            oct_ring(-7.2, -1.8, 0.85, 0.78 - 0.05 * stage_idx, 0.62),
            oct_ring(-1.0, -1.8, 0.85, 0.92, 0.72),
            oct_ring(4.8, -1.8, 0.85, 1.35 + 0.25 * stage_idx, 0.78 - 0.08 * stage_idx),
            oct_ring(7.4, -1.8, 0.85, 0.45 + 0.12 * stage_idx, 0.24),
        ], True, True, True)
        # Segunda peca do kit ao lado (cabeca de martelo/machadinha de manutencao)
        m.box(0.0, 2.2, 0.95, 3.6 + 0.45 * stage_idx, 1.35 + 0.15 * stage_idx, 0.85 - 0.06 * stage_idx)
        if stage_idx >= 3:
            # Ponta chanfrada + colarinho de encaixe
            m.cylinder((3.6 + 0.45 * stage_idx, 2.2, 0.95), (6.5, 2.2, 0.95), 0.88, segs=8, r1=0.18)
            m.cylinder((-4.2, 2.2, 0.95), (-6.8, 2.2, 0.95), 0.72, segs=8, r1=0.65)
        write_shape(f"Shape_Kit_{stage_idx}", m)

    # ---- 72. ForgeLeatherWrap.nif — Tiras de couro / empunhadura para acabamento na Morsa ----
    lw = Mesh()
    lw.cylinder((-2.8, 0.0, 0.8), (2.8, 0.0, 0.8), 1.05, segs=16)
    for k in range(5):
        kx = -2.2 + k * 1.1
        lw.cylinder((kx - 0.35, 0.0, 0.8), (kx + 0.35, 0.0, 0.8), 1.18, segs=16, r1=1.18)
    write_nif("ForgeLeatherWrap", [("LeatherGrip", lw, "leather", LEATHER_S)])

    # ---- 73. ForgeLeatherRing.nif — Volta continua de couro HD (sobrepoe suavemente formando empunhadura real sem vaos!) ----
    lr = Mesh()
    lr.lathe([
        (0.76, -0.74), (0.87, -0.58), (0.92, -0.18), (0.93, 0.18), (0.87, 0.58), (0.76, 0.74)
    ], segs=24, urep=2.0, vrep=1.0, axis="x")
    write_nif("ForgeLeatherRing", [("LeatherRing", lr, SKY_LEATHER, LEATHER_S)])

    # ---- 74. ForgeRivetPin.nif — Pino / rebite metalico 3D (aparece saltado e afunda quando cravado!) ----
    rp_stem = Mesh()
    rp_stem.cylinder((0.0, 0.0, 0.0), (0.0, 0.0, 1.55), 0.36, segs=12, r1=0.36)
    rp_stem.sphere((0.0, 0.0, 1.65), 0.72, 0.72, 0.42, rings=6, segs=14)
    write_nif("ForgeRivetPin", [("RivetPin", rp_stem, SKY_IRON, STEEL_S)])

    # ---- 75. ForgeStrapSeg.nif — Tira de couro 3D limpa (X=0..1) com furos de fivela e costura ----
    st_leather = Mesh()
    st_leather.box(0.50, 0.0, 0.16, 0.50, 0.96, 0.12, uv_scale=0.30)
    st_edge = Mesh()
    st_edge.box(0.50, 0.86, 0.24, 0.49, 0.08, 0.04, uv_scale=0.30)
    st_edge.box(0.50, -0.86, 0.24, 0.49, 0.08, 0.04, uv_scale=0.30)
    write_nif("ForgeStrapSeg", [
        ("StrapLeather", st_leather, SKY_LEATHER, LEATHER_S),
        ("StrapStitch",  st_edge,    SKY_LEATHER, LEATHER_S),
    ])

    # ---- 75b. ForgeBuckle.nif — Fivela metalica 3D rebitada na chapa (+X) com passador de couro para saida da tira! ----
    # Convencao: -X = lado de entrada da tira puxada; +X = aba rebitada na armadura + passador (keeper loop) onde a ponta sai!
    bk_iron = Mesh()
    # Aro retangular da fivela centrado em (0,0)
    bk_iron.box(0.0,  1.15, 0.34, 1.22, 0.22, 0.20, uv_scale=0.18)
    bk_iron.box(0.0, -1.15, 0.34, 1.22, 0.22, 0.20, uv_scale=0.18)
    bk_iron.box(-1.02, 0.0, 0.34, 0.22, 1.37, 0.20, uv_scale=0.18)
    bk_iron.box( 1.02, 0.0, 0.34, 0.22, 1.37, 0.20, uv_scale=0.18)
    # Barra central + pino de encaixe (lingua da fivela voltada para a entrada -X)
    bk_iron.cylinder((0.12, -1.12, 0.34), (0.12, 1.12, 0.34), 0.15, segs=10, r1=0.15)
    bk_iron.cylinder((0.12, 0.0, 0.48), (-1.04, 0.0, 0.44), 0.12, segs=10, r1=0.08)
    # Rebites metalicos prendendo a aba da fivela diretamente na chapa da armadura (+X)
    bk_iron.sphere((1.48,  0.54, 0.24), 0.24, 0.24, 0.15, rings=5, segs=10)
    bk_iron.sphere((1.48, -0.54, 0.24), 0.24, 0.24, 0.15, rings=5, segs=10)
    bk_iron.sphere((2.72,  0.00, 0.24), 0.26, 0.26, 0.16, rings=5, segs=10)
    bk_tab = Mesh()
    # Aba de couro fixa rebitada na chapa (lado +X da fivela, formando a base e a saida!)
    bk_tab.box(1.52, 0.0, 0.11, 1.48, 1.04, 0.11, uv_scale=0.25)
    # Passador (keeper loop) em arco de couro logo apos a fivela (+X = 2.08) por onde a ponta da tira atravessa!
    bk_tab.box(2.08,  1.06, 0.32, 0.32, 0.12, 0.24, uv_scale=0.25)
    bk_tab.box(2.08, -1.06, 0.32, 0.32, 0.12, 0.24, uv_scale=0.25)
    bk_tab.box(2.08,  0.00, 0.52, 0.32, 1.18, 0.09, uv_scale=0.25)
    write_nif("ForgeBuckle", [
        ("BuckleIron", bk_iron, SKY_IRON,    STEEL_S),
        ("BuckleBase", bk_tab,  SKY_LEATHER, LEATHER_S),
    ])

    # ---- 75b2. ForgeStrapAnchor.nif — Presilha de ancoragem rebitada na borda lateral da armadura (origem real da tira!) ----
    sa_tab = Mesh()
    sa_tab.box(-0.35, 0.0, 0.14, 1.10, 1.08, 0.14, uv_scale=0.25)
    sa_iron = Mesh()
    # Chapa/grampo metalico com 2 rebites prendendo o inicio da tira na lateral da couraca
    sa_iron.box(-0.55, 0.0, 0.28, 0.62, 1.14, 0.08, uv_scale=0.18)
    sa_iron.sphere((-0.55,  0.52, 0.36), 0.26, 0.26, 0.16, rings=5, segs=10)
    sa_iron.sphere((-0.55, -0.52, 0.36), 0.26, 0.26, 0.16, rings=5, segs=10)
    write_nif("ForgeStrapAnchor", [
        ("AnchorLeather", sa_tab,  SKY_LEATHER, LEATHER_S),
        ("AnchorIron",    sa_iron, SKY_IRON,    STEEL_S),
    ])

    # ---- 75b3. ForgePolishPad.nif — Bloco/pano de polimento 3D (empunhadura de madeira + almofada de pano/couro macio) ----
    pp_cloth = Mesh()
    pp_cloth.box(0.0, 0.0, 0.45, 2.35, 1.48, 0.45, uv_scale=0.14)
    pp_cloth.box(0.0, 0.0, 0.86, 2.15, 1.32, 0.12, uv_scale=0.14)
    pp_grip = Mesh()
    pp_grip.box(0.0, 0.0, 1.38, 1.78, 1.02, 0.44, uv_scale=0.10)
    pp_grip.cylinder((-1.45, 0.0, 1.65), (1.45, 0.0, 1.65), 0.34, segs=10, r1=0.34)
    write_nif("ForgePolishPad", [
        ("PolishCloth", pp_cloth, SKY_SACK, WOOD_S),
        ("PolishGrip",  pp_grip,  SKY_WOOD, WOOD_S),
    ])

    # ---- 75c. ForgeWorkMat.nif — Manta de couro de montagem no centro da bancada (Armadura & Escudo) ----
    wm_pad = Mesh()
    wm_pad.box(0.0, 0.0, 0.26, 23.0, 17.5, 0.26, uv_scale=0.06)
    wm_trim = Mesh()
    wm_trim.box(0.0,  16.6, 0.44, 22.6, 0.70, 0.10, uv_scale=0.08)
    wm_trim.box(0.0, -16.6, 0.44, 22.6, 0.70, 0.10, uv_scale=0.08)
    wm_trim.box(-22.1, 0.0, 0.44, 0.70, 16.0, 0.10, uv_scale=0.08)
    wm_trim.box( 22.1, 0.0, 0.44, 0.70, 16.0, 0.10, uv_scale=0.08)
    wm_studs = Mesh()
    for sx in (-21.0, 21.0):
        for sy in (-15.5, 15.5):
            wm_studs.cylinder((sx, sy, 0.48), (sx, sy, 0.78), 0.65, segs=12, r1=0.52)
    write_nif("ForgeWorkMat", [
        ("WorkMatLeather", wm_pad,   SKY_LEATHER, LEATHER_S),
        ("WorkMatTrim",    wm_trim,  SKY_LEATHER, LEATHER_S),
        ("WorkMatStuds",   wm_studs, SKY_IRON,    IRON_S),
    ])

    # ---- 76. ForgeGrindFrame.nif — Cavalete rustico de madeira do rebolo giratorio (estilo KCD2!) ----
    gf_wood = Mesh()
    # Duas vigas longitudinais laterais onde a roda gira no meio (X = +-6.4)
    gf_wood.box(-6.4, 0.0, 24.0, 1.45, 19.5, 2.2, uv_scale=0.06)
    gf_wood.box(6.4, 0.0, 24.0, 1.45, 19.5, 2.2, uv_scale=0.06)
    # Travessas frontal e traseira (Y = +-17.2)
    gf_wood.box(0.0, -17.2, 23.2, 8.2, 1.8, 2.2, uv_scale=0.06)
    gf_wood.box(0.0, 17.2, 23.2, 8.2, 1.8, 2.2, uv_scale=0.06)
    # 4 pernas robustas indo ate Z = 0
    for px in (-6.4, 6.4):
        for py in (-15.5, 15.5):
            gf_wood.box(px, py, 11.2, 1.55, 1.65, 11.2, uv_scale=0.06)
    # Cocho de madeira embaixo da roda + travessas inferiores
    gf_wood.box(0.0, 0.0, 9.2, 5.2, 15.0, 1.2, uv_scale=0.06)
    gf_wood.box(-6.4, 0.0, 7.5, 1.1, 15.5, 1.1, uv_scale=0.06)
    gf_wood.box(6.4, 0.0, 7.5, 1.1, 15.5, 1.1, uv_scale=0.06)
    gf_iron = Mesh()
    # Mancais de ferro no centro das vigas (eixo em Z = 25.5) + manivela/pedal lateral
    gf_iron.box(-6.4, 0.0, 26.5, 1.8, 2.2, 1.2, uv_scale=0.14)
    gf_iron.box(6.4, 0.0, 26.5, 1.8, 2.2, 1.2, uv_scale=0.14)
    gf_iron.cylinder((-10.5, 0.0, 25.5), (10.5, 0.0, 25.5), 0.78, segs=12, r1=0.78)
    gf_iron.cylinder((-10.2, 0.0, 25.5), (-10.2, -5.5, 22.0), 0.55, segs=10, r1=0.55)
    write_nif("ForgeGrindFrame", [
        ("GrindWood", gf_wood, "wood", WOOD_S),
        ("GrindIron", gf_iron, "iron", STEEL_S),
    ])

    # ---- 77. ForgeGrindWheel.nif — Roda de pedra giratoria centrada em (0,0,0) eixo X! ----
    gw_stone = Mesh()
    # Perfil de roda grossa de arenito (raio 14.5, largura X = -3.8..+3.8) com chanfro natural
    gw_stone.lathe([
        (2.2, -3.8), (13.8, -3.8), (14.5, -3.2), (14.5, 3.2), (13.8, 3.8), (2.2, 3.8)
    ], segs=40, urep=4.0, vrep=1.0, axis="x")
    gw_hub = Mesh()
    gw_hub.cylinder((-4.2, 0.0, 0.0), (4.2, 0.0, 0.0), 2.4, segs=16, r1=2.4)
    write_nif("ForgeGrindWheel", [
        ("GrindStone", gw_stone, "textures\\clutter\\blacksmith\\whetstone", STONE_S),
        ("GrindHub", gw_hub, "iron", STEEL_S),
    ])

    # ---- 78. ForgeDaggerTang.nif — Espiga metalica forjada (tang) normalizada de x=-0.08..+1.00 saindo da guarda ----
    tang = Mesh()
    tang_rings = [
        oct_ring(-0.08, 0.0, 0.0, 0.082, 0.044),
        oct_ring( 0.04, 0.0, 0.0, 0.080, 0.042),
        oct_ring( 0.25, 0.0, 0.0, 0.072, 0.038),
        oct_ring( 0.55, 0.0, 0.0, 0.064, 0.034),
        oct_ring( 0.85, 0.0, 0.0, 0.054, 0.030),
        oct_ring( 0.96, 0.0, 0.0, 0.042, 0.024),
        oct_ring( 1.00, 0.0, 0.0, 0.024, 0.016),
    ]
    tang.loft(tang_rings, closed_u=True, cap_start=True, cap_end=True)
    write_nif("ForgeDaggerTang", [
        ("DaggerTang", tang, SKY_IRON, STEEL_S),
    ])


if __name__ == "__main__":
    build_all()
