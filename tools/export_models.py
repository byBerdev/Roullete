"""Bake the supplied Unity FBXs into the indexed meshes used by the 3DS port.

blender -b -t 2 --python tools/export_models.py -- /path/to/Assets romfs
"""
import struct
import sys
from array import array
from pathlib import Path

import bpy
from mathutils import Vector

ASSETS, OUT = map(Path, sys.argv[sys.argv.index("--") + 1:])
ASSETS, OUT = ASSETS.resolve(), OUT.resolve()
OUT.mkdir(parents=True, exist_ok=True)

SHIRT, SHORTS, SOCKS, TRIM = 1, 2, 3, 4
# Object, hero triangles, teammate triangles, RGB, uniform material.
PARTS = [
    ("Camisa azul", 236, 36, (57, 110, 244), SHIRT),
    ("Calção branco", 170, 32, (238, 238, 216), SHORTS),
    ("Cabeça e contorno do rosto", 156, 34, (226, 166, 119), 0),
    ("Cabelo curto com entradas", 70, 17, (70, 44, 34), 0),
    ("Pescoço", 38, 0, (214, 151, 109), 0),
    ("Número 10 • costas.001", 88, 0, (248, 239, 200), TRIM),
    ("Faixa vermelha 1", 44, 0, (245, 64, 84), TRIM),
    ("Faixa vermelha 1.001", 44, 0, (245, 64, 84), TRIM),
]
for side in ("D", "E"):
    PARTS.extend([
        (f"Manga.{side}", 72, 20, (72, 126, 249), SHIRT),
        (f"Braço e mão.{side}", 128, 36, (223, 159, 106), 0),
        (f"Perna.{side}", 85, 23, (216, 151, 101), 0),
        (f"Meião vermelho.{side}", 66, 23, (212, 53, 75), SOCKS),
        (f"Chuteira de couro.{side}", 65, 22, (52, 56, 70), 0),
    ])

# The clip order is shared with Motion in include/game.h.
CLIPS = [
    ("Zidane@Offensive Idle.fbx", 1, 44, True),
    ("Zidane@Jog Forward.fbx", 1, 26, True),
    ("Zidane@Sprint.fbx", 1, 17, True),
    ("Zidane@Soccer Pass.fbx", 1, 31, False),
    ("Zidane@Kick Soccerball.fbx", 1, 18, False),
    ("Zidane@Soccer Spin.fbx", 1, 39, True),
    ("Scissor Kick.fbx", 9, 71, False),
]
LIGHT = Vector((-0.46, -0.44, 0.77)).normalized()


def load_fbx(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path))


def simplified(obj, budget):
    original = obj.data
    original.calc_loop_triangles()
    modifier = obj.modifiers.new("3DS triangle budget", "DECIMATE")
    modifier.ratio = min(1.0, budget / len(original.loop_triangles))
    modifier.use_collapse_triangulate = True
    graph = bpy.context.evaluated_depsgraph_get()
    evaluated = obj.evaluated_get(graph)
    mesh = evaluated.to_mesh()
    mesh.calc_loop_triangles()
    matrix = obj.matrix_world
    normal_matrix = matrix.to_3x3().inverted().transposed()
    points = [(matrix @ v.co, (normal_matrix @ v.normal).normalized()) for v in mesh.vertices]
    triangles = [tuple(face.vertices) for face in mesh.loop_triangles]
    evaluated.to_mesh_clear()
    obj.modifiers.remove(modifier)
    return points, triangles


def band(value, joints):
    if value <= joints[0][0]:
        return [(joints[0][1], 1.0)]
    for (a, first), (b, second) in zip(joints, joints[1:]):
        if value < b:
            factor = (value - a) / (b - a)
            return [(first, 1.0 - factor), (second, factor)]
    return [(joints[-1][1], 1.0)]


def weights(name, point):
    x, y, z = point
    side = "Left" if x > 0.0 else "Right"
    if name.startswith(("Cabeça", "Cabelo")):
        return [("Head", 1.0)]
    if name.startswith("Braço"):
        return band(abs(x), [(0.30, side + "Shoulder"), (0.39, side + "Arm"),
                             (0.51, side + "Arm"), (0.60, side + "ForeArm"),
                             (0.72, side + "ForeArm"), (0.81, side + "Hand")])
    if name.startswith("Manga"):
        return band(abs(x), [(0.15, "Spine2"), (0.27, side + "Shoulder"),
                             (0.40, side + "Arm")])
    if name.startswith("Chuteira"):
        return band(-y, [(0.08, side + "Foot"), (0.16, side + "ToeBase")])
    if name.startswith(("Perna", "Meião")):
        return band(z, [(0.09, side + "Foot"), (0.15, side + "Leg"),
                        (0.36, side + "Leg"), (0.45, side + "UpLeg")])
    if name.startswith("Calção"):
        return band(z, [(0.74, side + "UpLeg"), (0.88, "Hips")])
    if name == "Pescoço":
        return band(z, [(1.47, "Spine2"), (1.61, "Neck"), (1.67, "Head")])
    return band(z, [(0.98, "Hips"), (1.12, "Spine"), (1.26, "Spine1"),
                    (1.43, "Spine2"), (1.62, "Neck")])


def make_player(detail):
    vertices, indices, colors = [], [], bytearray()
    for name, hero, team, rgb, slot in PARTS:
        budget = hero if detail else team
        if not budget:
            continue
        points, triangles = simplified(bpy.data.objects[name], budget)
        offset = len(vertices)
        for point, normal in points:
            vertices.append((point, weights(name, point)))
            shade = 0.70 + 0.30 * max(0.0, normal.dot(LIGHT))
            colors.extend([round(c * shade) for c in rgb] + [slot, round(shade * 255)])
        indices.extend(offset + index for tri in triangles for index in tri)
    return vertices, indices, colors


def poses():
    for name, start, end, pin_root in CLIPS:
        load_fbx(ASSETS / "Anims" / name)
        rig = next(obj for obj in bpy.data.objects if obj.type == "ARMATURE")
        rest_inverse = {
            bone.name.split(":")[-1]: (rig.matrix_world @ bone.matrix_local).inverted()
            for bone in rig.data.bones
        }
        hip = next(bone for bone in rig.pose.bones if bone.name.endswith(":Hips"))
        fps = bpy.context.scene.render.fps
        frames = max(2, round((end - start) / fps * 24) + 1)
        result = []
        for index in range(frames):
            frame = start + (end - start) * index / (frames - 1)
            bpy.context.scene.frame_set(int(frame), subframe=frame % 1.0)
            root = rig.matrix_world @ hip.head
            transforms = {
                bone.name.split(":")[-1]: (
                    rig.matrix_world @ bone.matrix @ rest_inverse[bone.name.split(":")[-1]]
                )
                for bone in rig.pose.bones
            }
            center = Vector((root.x, root.y, 0.0)) if pin_root else Vector((0, 0, 0))
            result.append((transforms, center))
        print(name, frames, "frames")
        yield result


def write_player(path, data, animations):
    vertices, indices, colors = data
    with path.open("wb") as out:
        out.write(struct.pack("<4sHHH", b"RLM1", len(vertices), len(indices), len(animations)))
        out.write(struct.pack("<" + "H" * len(animations), *(len(anim) for anim in animations)))
        out.write(colors)
        out.write(struct.pack("<" + "H" * len(indices), *indices))
        for frames in animations:
            for transforms, center in frames:
                coords = array("h")
                deformed = []
                for rest, influences in vertices:
                    point = sum((weight * (transforms[joint] @ rest)
                                 for joint, weight in influences), Vector((0, 0, 0))) - center
                    deformed.append(point)
                # Correct small floor penetrations from retargeting boots.
                floor = min(0.0, min(point.z for point in deformed))
                for point in deformed:
                    coords.extend(round(component * 2048.0)
                                  for component in (point.x, point.z - floor, -point.y))
                if sys.byteorder != "little":
                    coords.byteswap()
                out.write(coords.tobytes())
    print(path.name, len(vertices), "vertices,", len(indices) // 3, "triangles")


# Primary shell, concrete tiers, stairs, openings, roof edges and floodlights.
# The FBX has thousands of individual seats, represented by colored rows in the game.
STADIUM_PARTS = {
    0: (96, (146, 34, 58)),
    6: (1200, (43, 54, 81)),
    8: (410, (191, 46, 65)),
    9: (550, (68, 91, 116)),
    10: (420, (66, 80, 101)),
    12: (24, (34, 54, 63)),
    20: (700, (199, 48, 64)),
    21: (48, (102, 113, 131)),
    22: (80, (62, 109, 125)),
    23: (420, (46, 76, 98)),
    25: (800, (28, 32, 50)),
    26: (800, (133, 144, 166)),
    27: (740, (63, 94, 130)),
    216: (2600, (86, 94, 122)),
    217: (2600, (99, 106, 135)),
    218: (650, (34, 44, 65)),
    221: (230, (77, 92, 117)),
    222: (300, (219, 247, 250)),
}


def write_stadium():
    load_fbx(ASSETS / "Stadium1.fbx")
    raw = bytearray()
    for index, (budget, rgb) in STADIUM_PARTS.items():
        obj = bpy.data.objects[f"Object_{index}"]
        points, triangles = simplified(obj, budget)
        for tri in triangles:
            face = [points[i][0] for i in tri]
            normal = (face[1] - face[0]).cross(face[2] - face[0]).normalized()
            shade = 0.73 + 0.27 * abs(normal.dot(LIGHT))
            tint = tuple(round(c * shade) for c in rgb)
            for x, y, z in face:
                raw.extend(struct.pack("<fff4B", x * 23.8, (z - 0.427) * 11.0,
                                       -y * 23.8, *tint, 255))
    with (OUT / "stadium.rls").open("wb") as file:
        file.write(struct.pack("<4sI", b"RLS1", len(raw) // 16))
        file.write(raw)
    print("stadium.rls", len(raw) // 48, "triangles")


load_fbx(ASSETS / "Zidane.fbx")
hero = make_player(True)
team = make_player(False)
animations = list(poses())
write_player(OUT / "zidane.rlm", hero, animations)
write_player(OUT / "team.rlm", team, animations)
write_stadium()
