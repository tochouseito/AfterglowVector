"""Blender のバックグラウンド実行で編集用の格納庫を新規保存する。"""
import math
from pathlib import Path
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
from CarrierBay import PALETTE, build_bay, island_pose, tug_pose


class Assembly:
    def __init__(self):
        self.parts = {}
        self.uv = []

    def part(self, name):
        self.current = self.parts.setdefault(name, [])

    def face(self, mat, *points):
        start = len(self.uv)
        self.uv.extend([(0, 0)]*len(points))
        self.current.append((mat, [(x, -z, y) for x, y, z in points], start))

    def create(self, materials):
        for name, faces in self.parts.items():
            mesh = bpy.data.meshes.new(name)
            vertices, polygons = {}, []
            slots = {}
            for mat, points, _ in faces:
                polygons.append([vertices.setdefault(p, len(vertices)) for p in points])
                slots.setdefault(mat, len(slots))
            mesh.from_pydata(list(vertices), [], polygons)
            if mesh.validate():
                raise ValueError(name)
            for key in slots:
                mesh.materials.append(materials[key])
            uv = mesh.uv_layers.new() if "BayDeck" in slots else None
            for polygon, (mat, _, start) in zip(mesh.polygons, faces):
                polygon.material_index = slots[mat]
                if uv:
                    for i, loop in enumerate(polygon.loop_indices):
                        u, v = self.uv[start+i]
                        uv.data[loop].uv = (u, 1-v)
            mesh.update()
            bpy.context.scene.collection.objects.link(bpy.data.objects.new(name, mesh))


def save(path):
    if path.exists() or path.suffix != ".blend":
        raise ValueError("保存先には新しい .blend ファイルを指定してください")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials = {}
    for name, (r, g, b, glow) in PALETTE.items():
        mat = bpy.data.materials.new("Bay"+name)
        materials[mat.name] = mat
        mat.diffuse_color = (r, g, b, 1)
        if not mat.node_tree:
            mat.use_nodes = True
        shader = mat.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = mat.diffuse_color
        shader.inputs["Emission Color"].default_value = mat.diffuse_color
        shader.inputs["Emission Strength"].default_value = glow
        if name == "Deck":
            tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
            tex.image = bpy.data.images.load(str(path.parents[2]/"Content/Textures/BayDeck.png"))
            tex.location = (-540, 200)
            mat.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    assembly = Assembly()
    build_bay(assembly)
    build_bay(assembly, "FlightDeck")
    build_bay(assembly, "Lift")
    prepared = path.parents[1]/"Prepared"
    if not (prepared/"Island.glb").is_file():
        build_bay(assembly, "Island")
    assembly.create(materials)
    for name, label, pose in (("Tug", "14 Deck tractor", tug_pose), ("Island", "19 Bridge", island_pose)):
        model = prepared/(name+".glb")
        if not model.is_file():
            continue
        bpy.ops.import_scene.gltf(filepath=str(model))
        obj, = [o for o in bpy.context.selected_objects if o.type == "MESH"]
        obj.name = label
        # GLB 読込後は Z-up。ゲームと共通の接地位置、縮尺、方位を使う。
        bounds = list(zip(*obj.bound_box))
        center = [(min(v)+max(v))/2 for v in bounds]
        (x, y, z), size, yaw = pose((center[0], center[2], -center[1]),
                                        tuple(obj.dimensions[i] for i in (0, 2, 1)))
        obj.location = x, -z, y
        obj.scale = (size,)*3
        obj.rotation_euler = (0, 0, yaw)
    scene = bpy.context.scene
    bpy.ops.object.camera_add(location=(0, 0, 1.82), rotation=(math.pi/2, 0, 0))
    scene.camera = bpy.context.object
    scene.camera.data.angle = 2*math.atan(math.tan(math.radians(17))*16/9)
    for x, y, power in ((0, 12, 550), (-4, 14, 350), (6, 17, 1200)):
        bpy.ops.object.light_add(type="AREA", location=(x, y, 5.4))
        light = bpy.context.object.data
        light.energy, light.size = power, 5
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            area.spaces.active.region_3d.view_perspective = "CAMERA"
            area.spaces.active.shading.color_type = "MATERIAL"
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True)


if __name__ == "__main__":
    save(Path(sys.argv[sys.argv.index("--")+1]).resolve())
