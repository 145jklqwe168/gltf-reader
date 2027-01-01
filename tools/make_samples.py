#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Generates the two sample models that ship with the player.

  box.gltf      - a box with a hinged lid, clip name "animation.model.new"
  skinned.gltf  - a 2 bone skinned strip, to exercise the CPU skinner

Run:  python make_samples.py   (writes the files next to the script's parent dir)
"""
import base64
import json
import math
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.dirname(HERE)


def box_geometry(x0, x1, y0, y1, z0, z1):
    """Axis aligned box: returns verts [(p,n,uv)], indices."""
    faces = [
        ((0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
        ((0, 0, -1), [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)]),
        ((1, 0, 0), [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)]),
        ((-1, 0, 0), [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)]),
        ((0, 1, 0), [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)]),
        ((0, -1, 0), [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]),
    ]
    verts = []
    idx = []
    for n, quad in faces:
        base = len(verts)
        uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
        for p, uv in zip(quad, uvs):
            verts.append((p, n, uv))
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]
    return verts, idx


class Buf(object):
    def __init__(self):
        self.data = bytearray()

    def add(self, fmt, values):
        off = len(self.data)
        self.data += struct.pack("<" + fmt, *values)
        # keep 4 byte alignment between views
        while len(self.data) % 4:
            self.data += b"\x00"
        return off


def build_gltf(nodes, meshes, accessors, views, buffer_bytes, animations, skins=None,
               scene_nodes=(0,)):
    gltf = {
        "asset": {"version": "2.0", "generator": "box sample generator"},
        "scene": 0,
        "scenes": [{"nodes": list(scene_nodes)}],
        "nodes": nodes,
        "meshes": meshes,
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{
            "byteLength": len(buffer_bytes),
            "uri": "data:application/octet-stream;base64," +
                   base64.b64encode(bytes(buffer_bytes)).decode("ascii"),
        }],
        "animations": animations,
    }
    if skins:
        gltf["skins"] = skins
    return gltf


def make_box():
    buf = Buf()
    accessors = []
    views = []
    meshes = []

    # --- base slab
    verts, idx = box_geometry(-0.7, 0.7, 0.0, 0.5, -0.5, 0.5)
    pos_off = buf.add("3f" * len(verts), [c for p, n, uv in verts for c in p])
    nrm_off = buf.add("3f" * len(verts), [c for p, n, uv in verts for c in n])
    uv_off = buf.add("2f" * len(verts), [c for p, n, uv in verts for c in uv])
    idx_off = buf.add("H" * len(idx), idx)

    views += [
        {"buffer": 0, "byteOffset": pos_off, "byteLength": len(verts) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": nrm_off, "byteLength": len(verts) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": uv_off, "byteLength": len(verts) * 8, "target": 34962},
        {"buffer": 0, "byteOffset": idx_off, "byteLength": len(idx) * 2, "target": 34963},
    ]
    xs = [p[0] for p, n, uv in verts]
    ys = [p[1] for p, n, uv in verts]
    zs = [p[2] for p, n, uv in verts]
    base_acc = len(accessors)
    accessors += [
        {"bufferView": 0, "componentType": 5126, "count": len(verts), "type": "VEC3",
         "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]},
        {"bufferView": 1, "componentType": 5126, "count": len(verts), "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": len(verts), "type": "VEC2"},
        {"bufferView": 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
    ]
    meshes.append({"name": "base", "primitives": [{
        "attributes": {"POSITION": base_acc, "NORMAL": base_acc + 1, "TEXCOORD_0": base_acc + 2},
        "indices": base_acc + 3, "material": 0}]})

    # --- lid, geometry relative to its hinge (0, 0.5, 0.5)
    lv, li = box_geometry(-0.7, 0.7, 0.0, 0.07, -1.0, 0.0)
    pos_off = buf.add("3f" * len(lv), [c for p, n, uv in lv for c in p])
    nrm_off = buf.add("3f" * len(lv), [c for p, n, uv in lv for c in n])
    uv_off = buf.add("2f" * len(lv), [c for p, n, uv in lv for c in uv])
    idx_off = buf.add("H" * len(li), li)
    base_view = len(views)
    views += [
        {"buffer": 0, "byteOffset": pos_off, "byteLength": len(lv) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": nrm_off, "byteLength": len(lv) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": uv_off, "byteLength": len(lv) * 8, "target": 34962},
        {"buffer": 0, "byteOffset": idx_off, "byteLength": len(li) * 2, "target": 34963},
    ]
    xs = [p[0] for p, n, uv in lv]
    ys = [p[1] for p, n, uv in lv]
    zs = [p[2] for p, n, uv in lv]
    lid_acc = len(accessors)
    accessors += [
        {"bufferView": base_view, "componentType": 5126, "count": len(lv), "type": "VEC3",
         "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]},
        {"bufferView": base_view + 1, "componentType": 5126, "count": len(lv), "type": "VEC3"},
        {"bufferView": base_view + 2, "componentType": 5126, "count": len(lv), "type": "VEC2"},
        {"bufferView": base_view + 3, "componentType": 5123, "count": len(li), "type": "SCALAR"},
    ]
    meshes.append({"name": "lid", "primitives": [{
        "attributes": {"POSITION": lid_acc, "NORMAL": lid_acc + 1, "TEXCOORD_0": lid_acc + 2},
        "indices": lid_acc + 3, "material": 1}]})

    # --- animation: lid opens, holds, closes  (rotation around local +X, +angle = up)
    times = [0.0, 0.9, 1.7, 2.6]
    angles = [0.0, 1.83, 1.83, 0.0]     # radians (~+105 deg, lid swings up)

    def quat_x(a):
        return [math.sin(a * 0.5), 0.0, 0.0, math.cos(a * 0.5)]

    t_off = buf.add("f" * len(times), times)
    q_off = buf.add("f" * (4 * len(times)), [c for a in angles for c in quat_x(a)])
    v0 = len(views)
    views += [
        {"buffer": 0, "byteOffset": t_off, "byteLength": 4 * len(times)},
        {"buffer": 0, "byteOffset": q_off, "byteLength": 16 * len(times)},
    ]
    a_in = len(accessors)
    accessors += [
        {"bufferView": v0, "componentType": 5126, "count": len(times), "type": "SCALAR",
         "min": [min(times)], "max": [max(times)]},
        {"bufferView": v0 + 1, "componentType": 5126, "count": len(times), "type": "VEC4"},
    ]

    nodes = [
        {"name": "Box", "children": [1, 2]},
        {"name": "base", "mesh": 0},
        {"name": "lid", "mesh": 1, "translation": [0.0, 0.5, 0.5]},
    ]
    animations = [{
        "name": "animation.model.new",
        "samplers": [{"input": a_in, "output": a_in + 1, "interpolation": "LINEAR"}],
        "channels": [{"sampler": 0, "target": {"node": 2, "path": "rotation"}}],
    }]
    gltf = build_gltf(nodes, meshes, accessors, views, buf.data, animations)
    gltf["materials"] = [
        {"name": "wood", "pbrMetallicRoughness": {"baseColorFactor": [0.55, 0.38, 0.24, 1.0],
                                                  "metallicFactor": 0.0, "roughnessFactor": 0.9}},
        {"name": "lid", "pbrMetallicRoughness": {"baseColorFactor": [0.86, 0.72, 0.32, 1.0],
                                                 "metallicFactor": 0.0, "roughnessFactor": 0.7}},
    ]
    path = os.path.join(OUT, "box.gltf")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(gltf, f, ensure_ascii=False, indent=1)
    print("wrote", path)


def make_skinned():
    """A vertical strip (y 0..1) driven by 2 joints, one clip 'wave'."""
    buf = Buf()
    accessors = []
    views = []

    # grid 1 x 9 vertices, 1 quad wide
    verts = []
    rows = 9
    for r in range(rows):
        y = r / (rows - 1.0)
        for x in (-0.15, 0.15):
            verts.append((x, y, 0.0))
    idx = []
    for r in range(rows - 1):
        a = r * 2
        idx += [a, a + 1, a + 3, a, a + 3, a + 2]

    pos_off = buf.add("3f" * len(verts), [c for v in verts for c in v])
    nrm_off = buf.add("3f" * len(verts), [0, 0, 1] * len(verts))
    uv_off = buf.add("2f" * len(verts), [c for v in verts for c in (v[0] + 0.15, v[1])])
    idx_off = buf.add("H" * len(idx), idx)
    views += [
        {"buffer": 0, "byteOffset": pos_off, "byteLength": len(verts) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": nrm_off, "byteLength": len(verts) * 12, "target": 34962},
        {"buffer": 0, "byteOffset": uv_off, "byteLength": len(verts) * 8, "target": 34962},
        {"buffer": 0, "byteOffset": idx_off, "byteLength": len(idx) * 2, "target": 34963},
    ]
    xs = [v[0] for v in verts]
    ys = [v[1] for v in verts]
    p_acc = len(accessors)
    accessors += [
        {"bufferView": 0, "componentType": 5126, "count": len(verts), "type": "VEC3",
         "min": [min(xs), min(ys), 0.0], "max": [max(xs), max(ys), 0.0]},
        {"bufferView": 1, "componentType": 5126, "count": len(verts), "type": "VEC3"},
        {"bufferView": 2, "componentType": 5126, "count": len(verts), "type": "VEC2"},
        {"bufferView": 3, "componentType": 5123, "count": len(idx), "type": "SCALAR"},
    ]

    # joints: 0 for y<0.5, 1 for y>=0.5 ; weights blend across the seam
    j4 = []
    w4 = []
    for x, y, z in verts:
        if y < 0.45:
            j4 += [0, 1, 0, 0]; w4 += [1.0, 0.0, 0.0, 0.0]
        elif y > 0.55:
            j4 += [1, 0, 0, 0]; w4 += [1.0, 0.0, 0.0, 0.0]
        else:
            j4 += [0, 1, 0, 0]; w4 += [0.5, 0.5, 0.0, 0.0]
    jag_off = buf.add("4B" * len(verts), j4)
    wgt_off = buf.add("4f" * len(verts), w4)
    v5 = len(views)
    views += [
        {"buffer": 0, "byteOffset": jag_off, "byteLength": len(verts) * 4, "target": 34962},
        {"buffer": 0, "byteOffset": wgt_off, "byteLength": len(verts) * 16, "target": 34962},
    ]
    accessors += [
        {"bufferView": v5, "componentType": 5121, "count": len(verts), "type": "VEC4"},
        {"bufferView": v5 + 1, "componentType": 5126, "count": len(verts), "type": "VEC4"},
    ]

    # inverse bind matrices: joint 0 at origin, joint 1 at y=0.5 -> inverse is translate(0,-0.5,0)
    ibm = [
        1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
        1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -0.5, 0, 1,
    ]
    ibm_off = buf.add("32f", ibm)
    views.append({"buffer": 0, "byteOffset": ibm_off, "byteLength": 16 * 4 * 2})
    acc_ibm = len(accessors)
    accessors.append({"bufferView": len(views) - 1, "componentType": 5126,
                      "count": 2, "type": "MAT4"})

    # clip: joint 1 bends
    times = [0.0, 0.8, 1.6, 2.4]
    angles = [0.0, 0.9, -0.9, 0.0]
    t_off = buf.add("f" * len(times), times)
    q_off = buf.add("f" * (4 * len(times)),
                    [c for a in angles for c in (math.sin(a * .5), 0.0, 0.0, math.cos(a * .5))])
    v6 = len(views)
    views += [
        {"buffer": 0, "byteOffset": t_off, "byteLength": 4 * len(times)},
        {"buffer": 0, "byteOffset": q_off, "byteLength": 16 * len(times)},
    ]
    a_in = len(accessors)
    accessors += [
        {"bufferView": v6, "componentType": 5126, "count": len(times), "type": "SCALAR",
         "min": [min(times)], "max": [max(times)]},
        {"bufferView": v6 + 1, "componentType": 5126, "count": len(times), "type": "VEC4"},
    ]

    nodes = [
        {"name": "root", "children": [1], "mesh": 0, "skin": 0},
        {"name": "bone0"},
        {"name": "bone1", "translation": [0.0, 0.5, 0.0]},
    ]
    # bone1 must be a child of bone0
    nodes[1]["children"] = [2]
    meshes = [{"name": "strip", "primitives": [{
        "attributes": {"POSITION": p_acc, "NORMAL": p_acc + 1, "TEXCOORD_0": p_acc + 2,
                       "JOINTS_0": p_acc + 4, "WEIGHTS_0": p_acc + 5},
        "indices": p_acc + 3, "material": 0}]}]
    skins = [{"joints": [1, 2], "inverseBindMatrices": acc_ibm}]
    animations = [{
        "name": "wave",
        "samplers": [{"input": a_in, "output": a_in + 1, "interpolation": "LINEAR"}],
        "channels": [{"sampler": 0, "target": {"node": 2, "path": "rotation"}}],
    }]
    gltf = build_gltf(nodes, meshes, accessors, views, buf.data, animations, skins,
                      scene_nodes=(0,))
    gltf["materials"] = [{"name": "skin", "pbrMetallicRoughness": {
        "baseColorFactor": [0.35, 0.72, 0.85, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.6}}]
    path = os.path.join(OUT, "skinned.gltf")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(gltf, f, ensure_ascii=False, indent=1)
    print("wrote", path)


if __name__ == "__main__":
    make_box()
    make_skinned()
