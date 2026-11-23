"""Run with Blender --background --factory-startup --python <this file>."""
from pathlib import Path
import math
import bpy
import numpy as np
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Resource/Sangeuneul_v01/Nature"
OUTPUT = ROOT / "SimpleGame/Assets/Scenery"
OUTPUT.mkdir(parents=True, exist_ok=True)

for name, height_px, half_width in [("Pine_A", 184, 88), ("Rock_1", 52, 48)]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=str(SOURCE / (name + ".glb")))
    meshes = [o for o in scene.objects if o.type == "MESH"]
    points = [o.matrix_world @ v.co for o in meshes for v in o.data.vertices]
    low = Vector([min(p[i] for p in points) for i in range(3)])
    high = Vector([max(p[i] for p in points) for i in range(3)])
    foot = Vector(((low.x + high.x)/2, (low.y + high.y)/2, low.z))
    direction = Vector((1,-1,0.8165)).normalized()
    rotation = (-direction).to_track_quat("-Z","Y")
    up = rotation @ Vector((0,1,0))
    right = rotation @ Vector((1,0,0))
    xs = [(p-foot).dot(right) for p in points]
    ys = [(p-foot).dot(up) for p in points]
    scale = max(max(map(abs,xs))/half_width, max(ys)/height_px, -min(ys)/18) * 224
    target = foot + up * (90/224 * scale)
    bpy.ops.object.camera_add(location=target+direction*scale*3)
    camera = bpy.context.object
    camera.rotation_euler = rotation.to_euler()
    camera.data.type = "ORTHO"
    camera.data.ortho_scale = scale
    camera.data.clip_end = scale*10
    scene.camera = camera
    scene.world = bpy.data.worlds.new("Soft sky")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs[0].default_value = (.5,.57,.65,1)
    bpy.ops.object.light_add(type="SUN")
    sun = bpy.context.object
    sun.rotation_euler = (math.radians(36), math.radians(-28), math.radians(-30))
    sun.data.energy = 3
    sun.data.angle = math.radians(12)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = 224
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = str(OUTPUT / (name+".png"))
    bpy.ops.render.render(write_still=True)
    # Export the same color-managed render as uncompressed RGBA for OpenGL.
    scene.render.image_settings.file_format = "TARGA_RAW"
    tmp = OUTPUT / (name+".tga")
    bpy.data.images["Render Result"].save_render(str(tmp), scene=scene)
    raw = tmp.read_bytes()
    assert raw[2] == 2 and raw[16] == 32
    pixels = np.frombuffer(raw, dtype=np.uint8, count=224*224*4, offset=18+raw[0]).reshape((224,224,4))
    if not raw[17] & 32:
        pixels = pixels[::-1]
    assert pixels[:,:,3].max() > 240 and pixels[0,:,3].max() == 0
    (OUTPUT / (name+".rgba")).write_bytes(pixels[:,:,[2,1,0,3]].tobytes())
    tmp.unlink()
