#!/usr/bin/env python3
"""Static model in a pose (for example the hostage) from an OBJ exported from
Blender, in the same coordinates as the animated player model (gign.dsm).

    python3 tools/make_static_model.py assets/hostage/hostage.obj nitrofs/data/obj_Hostage.bin

Blender export (File > Export > Wavefront OBJ):
    - the same scene scale as the player model (the OBJ is in the units of the
      Blender scene: x0.01 here, like the MD5 export with Scale 0.01)
    - Forward -Z, Up Y (the defaults), UV and normals on, Triangulate off
    - the pose applied to the mesh, no armature
    - faces with 3 or 4 vertices only (no n-gons)

In the game, load it like the players: NE_ModelScaleI(PLAYER_ANIM_MODEL_SCALE)
and the rotation + PLAYER_ANIM_MODEL_ROTATION, then it faces the same way.

The script:
    - splits the quads bent more than 20 degrees into 2 triangles (a bent quad
      is drawn wrong by the DS)
    - moves the model up/down so its lowest point is at the feet of the player
      model (the floor), --no-floor to keep the height of the OBJ
    - runs obj2dl of Nitro Engine (texture 128x128, scale 0.01)
"""
import argparse
import glob
import math
import os
import subprocess
import sys
import tempfile

FLOOR = -533.7  # Feet of the player model, OBJ units (gign.md5mesh: -5.337)


def find_obj2dl():
    env = os.environ.get("OBJ2DL")
    if env:
        return env
    for pattern in ("/opt/blocksds/**/obj2dl.py", "/opt/wonderful/**/obj2dl.py"):
        found = glob.glob(pattern, recursive=True)
        if found:
            return found[0]
    sys.exit("obj2dl.py not found: set OBJ2DL=/path/to/obj2dl.py")


def bend(V, face):
    a, b, c, d = [V[int(x.split("/")[0]) - 1] for x in face]

    def sub(p, q): return [p[i] - q[i] for i in range(3)]

    def cross(p, q): return [p[1]*q[2]-p[2]*q[1], p[2]*q[0]-p[0]*q[2], p[0]*q[1]-p[1]*q[0]]

    def norm(p):
        l = math.sqrt(sum(x * x for x in p)) or 1
        return [x / l for x in p]

    n1 = norm(cross(sub(b, a), sub(c, a)))
    n2 = norm(cross(sub(c, a), sub(d, a)))
    dot = max(-1.0, min(1.0, sum(n1[k] * n2[k] for k in range(3))))
    return math.degrees(math.acos(dot))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--no-floor", action="store_true")
    ap.add_argument("--max-bend", type=float, default=20.0)
    args = ap.parse_args()

    lines = open(args.input, encoding="utf-8", errors="replace").read().splitlines()
    V = [tuple(map(float, l.split()[1:4])) for l in lines if l.startswith("v ")]
    dy = 0.0 if args.no_floor else FLOOR - min(v[1] for v in V)

    out, split = [], 0
    for l in lines:
        p = l.split()
        if p and p[0] == "v":
            x, y, z = map(float, p[1:4])
            l = f"v {x:.6f} {y + dy:.6f} {z:.6f}"
        elif p and p[0] == "f":
            if len(p) > 5:
                sys.exit(f"Face with {len(p) - 1} vertices (n-gon): split it in Blender")
            if len(p) == 5 and bend(V, p[1:]) > args.max_bend:
                a, b, c, d = p[1:]
                out += [f"f {a} {b} {c}", f"f {a} {c} {d}"]
                split += 1
                continue
        out.append(l)

    with tempfile.TemporaryDirectory() as tmp:
        obj = os.path.join(tmp, "model.obj")
        open(obj, "w").write("\n".join(out) + "\n")
        subprocess.check_call([sys.executable, find_obj2dl(), "--input", obj,
                               "--output", args.output, "--texture", "128", "128",
                               "--scale", "0.01"])
    print(f"Bent quads split: {split}, moved up by {dy:.1f} (OBJ units)")


if __name__ == "__main__":
    main()
