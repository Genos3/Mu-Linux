#!/usr/bin/env python3
"""Convert MU model files to aligned D3M v1 files for the Dreamcast.

D3M stores per-mesh descriptors and 32-byte-aligned geometry blocks. The
animation/bone section is kept in a pointer-free tail. Invalid/non-model BMD
tables are left alone for the legacy data-table readers.
"""
from __future__ import annotations

import argparse
import pathlib
import struct
import zlib

MAGIC = b"D3M\0"
VERSION = 2
HEADER_BYTES = 96
HEADER = struct.Struct("<4sHHIHHHHIIIII32s24s")
MESH = struct.Struct("<hhhhhIIIIIIH")
MESHLET = struct.Struct("<IIHHI")
MESHLET_VERTICES = 64
XOR_KEY = bytes((0xD1, 0x73, 0x52, 0xF6, 0xD2, 0x9A, 0xCB, 0x27,
                 0x3E, 0xAF, 0x59, 0x31, 0x37, 0xB3, 0xE7, 0xA2))


def align32(n: int) -> int:
    return (n + 31) & ~31


IDENTITY = (1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0)


def euler_to_quat(e):
    # Port of EulerToQuat (Render_LegacyTransforms.cpp:90) with k = 0.5.
    import math
    k = 0.5
    sz, cz = math.sin(e[2] * k), math.cos(e[2] * k)
    sy, cy = math.sin(e[1] * k), math.cos(e[1] * k)
    sx, cx = math.sin(e[0] * k), math.cos(e[0] * k)
    sxcy, cxsy, sxsy = sx * cy, cx * sy, sx * sy
    return (sxcy * cz - cxsy * sz,
            sxcy * sz + cxsy * cz,
            cx * cy * sz - sxsy * cz,
            cx * cy * cz + sxsy * sz)


def quat_to_matrix(q):
    # Port of QuatToMatrix (Render_LegacyTransforms.cpp:106).
    x2, z2, y2 = q[1] * q[1], q[2] * q[2], q[0] * q[0]
    m = [0.0] * 12
    m[0] = 1.0 - (x2 + x2) - (z2 + z2)
    t = q[0] * q[1] + q[2] * q[3]; m[4] = t + t
    m[8] = (q[2] * q[0] + q[2] * q[0]) - (q[3] * q[1] + q[3] * q[1])
    m[1] = (q[0] * q[1] + q[0] * q[1]) - (q[2] * q[3] + q[2] * q[3])
    m[5] = 1.0 - (y2 + y2) - (z2 + z2)
    t = q[0] * q[3] + q[2] * q[1]; m[9] = t + t
    t = q[3] * q[1] + q[2] * q[0]; m[2] = t + t
    m[6] = (q[2] * q[1] + q[2] * q[1]) - (q[0] * q[3] + q[0] * q[3])
    m[10] = 1.0 - (y2 + y2) - (x2 + x2)
    return m


def concat_transforms(p, r):
    # Port of R_ConcatTransforms (Render_LegacyTransforms.cpp:72).
    return (
        p[2] * r[8] + p[1] * r[4] + p[0] * r[0],
        p[2] * r[9] + p[0] * r[1] + p[1] * r[5],
        p[2] * r[10] + p[0] * r[2] + p[1] * r[6],
        p[2] * r[11] + p[0] * r[3] + p[1] * r[7] + p[3],
        p[4] * r[0] + p[5] * r[4] + p[6] * r[8],
        p[4] * r[1] + p[5] * r[5] + p[6] * r[9],
        p[4] * r[2] + p[5] * r[6] + p[6] * r[10],
        p[4] * r[3] + p[5] * r[7] + p[6] * r[11] + p[7],
        r[0] * p[8] + p[9] * r[4] + p[10] * r[8],
        r[1] * p[8] + p[9] * r[5] + p[10] * r[9],
        r[2] * p[8] + p[9] * r[6] + p[10] * r[10],
        r[3] * p[8] + p[9] * r[7] + p[10] * r[11] + p[11],
    )


def transform_point(p, m):
    # Port of Vector_Transform (Math_3D.cpp:139).
    return (p[0] * m[0] + p[2] * m[2] + p[1] * m[1] + m[3],
            m[6] * p[2] + m[5] * p[1] + m[4] * p[0] + m[7],
            m[10] * p[2] + m[9] * p[1] + m[8] * p[0] + m[11])


def runtime_arena_bytes(meshes, actions, bone_dummies, mesh_names, meshlets) -> int:
    total = 0
    def alloc(size: int) -> None:
        nonlocal total
        total += align32(size)
    nm = max(len(meshes), 1)
    na = max(len(actions), 1)
    nb = max(len(bone_dummies), 1)
    # DC runtime structure sizes: ClothModelMesh=48 (D3M v2 adds the meshlet
    # pointer and count), ModelAction=16, ModelBone=140,
    # ModelAnimationKeys=12 (all SH4 pointers are 32-bit).
    alloc(nm * 48); alloc(nb * 140); alloc(na * 16)
    alloc(nm * 32); alloc(nm * 2)
    for (counts, parts), tex_name, clusters in zip(meshes, mesh_names, meshlets):
        vc, nc, uvc, tc, _ = counts
        alloc(vc * 16); alloc(nc * 20); alloc(uvc * 8); alloc(tc * 36)
        alloc(len(clusters) * 16)          # D3MMeshlet descriptors
        for vertex_map, local_indices in clusters:
            alloc(len(vertex_map) * 2)
            alloc(len(local_indices) * 2)
        marker = tex_name.split(b"\0", 1)[0].decode("ascii", "ignore").split("_", 1)
        if len(marker) == 2:
            flags = marker[1].split(".", 1)[0][:4]
            if flags and all(c in "RH SN".replace(" ", "") for c in flags):
                alloc(4)
    for frames, locked in actions:
        if locked:
            alloc(frames * 12)
    for dummy in bone_dummies:
        if dummy == 0:
            alloc(len(actions) * 12)
            for frames, _ in actions:
                alloc(frames * 12); alloc(frames * 12); alloc(frames * 16)
    return total


def decrypt_bmd(data: bytes) -> bytes:
    if len(data) < 42 or data[:3] != b"BMD":
        raise ValueError("not a model BMD")
    if data[3] == 0x0A:
        return data
    if data[3] != 0x0C or len(data) < 8:
        raise ValueError("unsupported model version")
    enc_size, = struct.unpack_from("<i", data, 4)
    if enc_size <= 0 or enc_size > len(data) - 8:
        raise ValueError("invalid encrypted payload length")
    out = bytearray(b"BMD\x0a")
    key = 0x5E
    for i, src in enumerate(data[8:8 + enc_size]):
        out.append(((src ^ XOR_KEY[i & 15]) - key) & 0xFF)
        key = (src + 0x3D) & 0xFF
    return bytes(out)


def convert(data: bytes) -> bytes:
    raw = decrypt_bmd(data)
    if raw[:3] != b"BMD" or len(raw) < 42:
        raise ValueError("bad normalized header")
    mesh_count, bone_count, action_count = struct.unpack_from("<hhh", raw, 36)
    if not (0 <= mesh_count <= 512 and 0 <= bone_count <= 512 and 0 <= action_count <= 512):
        raise ValueError("header is a non-model BMD table")
    if mesh_count == 0 and bone_count == 0 and action_count == 0:
        raise ValueError("header is a non-model BMD table")

    cursor = 42
    meshes = []
    mesh_names = []
    for _ in range(mesh_count):
        if cursor + 10 > len(raw):
            raise ValueError("truncated mesh header")
        vc, nc, uvc, tc, texture = struct.unpack_from("<hhhhh", raw, cursor)
        cursor += 10
        if min(vc, nc, uvc, tc) < 0:
            raise ValueError("negative mesh count")
        sizes = (vc * 16, nc * 20, uvc * 8, tc * 64, 32)
        parts = []
        for size in sizes:
            if cursor + size > len(raw):
                raise ValueError("truncated mesh data")
            parts.append(raw[cursor:cursor + size])
            cursor += size
        meshes.append(((vc, nc, uvc, tc, texture), parts))
        mesh_names.append(parts[-1])

    # Validate the action/bone tail before writing a file that would only fail
    # later during gameplay. The variable records are parsed by BMD_Load.cpp.
    tail_start = cursor
    actions = []
    for _ in range(action_count):
        if cursor + 3 > len(raw):
            raise ValueError("truncated action header")
        count, locked = struct.unpack_from("<hB", raw, cursor)
        cursor += 3
        if count < 0 or (locked and cursor + count * 12 > len(raw)):
            raise ValueError("invalid action frames")
        actions.append((count, bool(locked)))
        if locked:
            cursor += count * 12
    bone_dummies = []
    bones = []
    for _ in range(bone_count):
        if cursor >= len(raw):
            raise ValueError("truncated bone table")
        dummy = raw[cursor]
        bone_dummies.append(dummy)
        cursor += 1
        if dummy == 0:
            if cursor + 34 > len(raw):
                raise ValueError("truncated bone header")
            parent, = struct.unpack_from("<h", raw, cursor + 32)
            cursor += 34
            keys = []
            for count, _ in actions:
                if cursor + count * 24 > len(raw):
                    raise ValueError("truncated bone keyframes")
                positions = raw[cursor:cursor + count * 12]
                cursor += count * 12
                eulers = raw[cursor:cursor + count * 12]
                cursor += count * 12
                keys.append((positions, eulers))
            bones.append((parent, keys))
        else:
            bones.append(None)
    tail = raw[tail_start:cursor]

    # Split each mesh into meshlets of at most MESHLET_VERTICES distinct source
    # vertices. A meshlet stores a compact source-vertex map and local triangle
    # indices; bounds are intentionally omitted (no culling).
    meshlets = []
    for (counts, parts) in meshes:
        face_count = counts[3]
        faces = parts[3]
        clusters = []          # (vertex_map list, local indices list)
        cluster_sets = []
        for face in range(face_count):
            base = face * 64
            vertex_count = faces[base]
            # MeshTopology.cpp:63 - position index is at face+2, not face+10
            # (that field is the normal index).
            sources = [struct.unpack_from("<h", faces, base + 2 + i * 2)[0]
                       for i in range(vertex_count)]
            slot = None
            for index, used in enumerate(cluster_sets):
                if len(used | set(sources)) <= MESHLET_VERTICES:
                    slot = index
                    break
            if slot is None:
                cluster_sets.append(set())
                clusters.append(([], []))
                slot = len(clusters) - 1
            vertex_map, local_indices = clusters[slot]
            used = cluster_sets[slot]
            for source in sources:
                if source not in used:
                    used.add(source)
                    vertex_map.append(source)
            local_indices.extend(vertex_map.index(source) for source in sources)
        meshlets.append(clusters)

    runtime_bytes = runtime_arena_bytes(meshes, actions, bone_dummies, mesh_names, meshlets)

    table_offset = HEADER_BYTES
    out = bytearray(HEADER_BYTES + mesh_count * MESH.size)
    descriptors = []
    for (counts, parts), clusters in zip(meshes, meshlets):
        offsets = []
        for part in parts:
            out.extend(b"\0" * (align32(len(out)) - len(out)))
            offsets.append(len(out))
            out.extend(part)
        out.extend(b"\0" * (align32(len(out)) - len(out)))
        meshlet_table = len(out)
        offsets.append(meshlet_table)
        out.extend(b"\0" * (len(clusters) * MESHLET.size))
        records = []
        for vertex_map, local_indices in clusters:
            out.extend(b"\0" * (align32(len(out)) - len(out)))
            vertex_map_offset = len(out)
            out.extend(struct.pack("<%dH" % len(vertex_map), *vertex_map) if vertex_map else b"")
            out.extend(b"\0" * (align32(len(out)) - len(out)))
            indices_offset = len(out)
            out.extend(struct.pack("<%dH" % len(local_indices), *local_indices) if local_indices else b"")
            records.append((vertex_map_offset, indices_offset, len(vertex_map), len(local_indices)))
        for index, (vm, ix, vc, ic) in enumerate(records):
            struct.pack_into(MESHLET.format, out, meshlet_table + index * MESHLET.size,
                             vm, ix, vc, ic, 0)
        descriptors.append(MESH.pack(*counts, *offsets, len(clusters)))
    out.extend(b"\0" * (align32(len(out)) - len(out)))
    tail_offset = len(out)
    out.extend(tail)
    out.extend(b"\0" * (align32(len(out)) - len(out)))
    for i, desc in enumerate(descriptors):
        start = table_offset + i * MESH.size
        out[start:start + MESH.size] = desc
    name = raw[4:36]
    header = HEADER.pack(MAGIC, VERSION, HEADER_BYTES, len(out), mesh_count,
                         bone_count, action_count, 0, table_offset, tail_offset,
                         len(tail), zlib.crc32(out[HEADER_BYTES:]), runtime_bytes,
                         name, bytes(24))
    out[:HEADER_BYTES] = header
    return bytes(out)


def convert_tree(src: pathlib.Path, out: pathlib.Path) -> tuple[int, int]:
    converted = skipped = 0
    for path in sorted(src.rglob("*")):
        if not path.is_file() or path.suffix.lower() != ".bmd":
            continue
        dest = out / path.relative_to(src).with_suffix(".d3m")
        try:
            packed = convert(path.read_bytes())
        except (OSError, ValueError, struct.error) as exc:
            print(f"KEEP TABLE {path}: {exc}")
            skipped += 1
            continue
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(packed)
        # Remove a previously copied model file from the DC tree. The source
        # tree is never modified.
        old = out / path.relative_to(src)
        if old.exists() and old.resolve() != path.resolve():
            old.unlink()
        converted += 1
    return converted, skipped


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("src", type=pathlib.Path)
    ap.add_argument("out", type=pathlib.Path)
    args = ap.parse_args()
    ok, skipped = convert_tree(args.src, args.out)
    print(f"D3M: converted {ok} models; retained {skipped} non-model BMD tables")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
