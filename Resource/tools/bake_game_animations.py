"""Bake fixed-pivot v02 animation sheets. Blender only; no game execution."""
from pathlib import Path
import bpy, math, json, struct, zlib, sys
import numpy as np
from mathutils import Vector
ROOT=Path(__file__).resolve().parents[2]
SOURCE=ROOT/'Resource/Sangeuneul_Animation_v02'
OUT=SOURCE/'Sprites'
OUT.mkdir(parents=True,exist_ok=True)
CELL=96
COLS=32
ROWS=4

def png(path,pixels):
    def chunk(k,d):return struct.pack('>I',len(d))+k+d+struct.pack('>I',zlib.crc32(k+d)&0xffffffff)
    h,w,_=pixels.shape
    path.write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',w,h,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(b''.join(b'\0'+r.tobytes() for r in pixels)))+chunk(b'IEND',b''))

files=sorted((SOURCE/'Characters').glob('*.glb'))+sorted((SOURCE/'Animals').glob('*.glb'))
args=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
if args:files=[p for p in files if p.stem in args]
assert files
for path in files:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    scene=bpy.context.scene
    rig=next(o for o in scene.objects if o.type=='ARMATURE')
    rig.animation_data_create()
    for track in rig.animation_data.nla_tracks:track.mute=True
    actions=list(bpy.data.actions)
    clips=[]
    for key,count in [('Idle',1),('Walk',12),('Attack',8),('Run',8)]:
        action=next((a for a in actions if ('Attack_Slash' in a.name if key=='Attack' and path.parent.name=='Characters' else a.name.endswith('_'+key) or ('_'+key+'_') in a.name)),None)
        assert action,(path,key,[a.name for a in actions])
        rig.animation_data.action=action
        if action.slots:rig.animation_data.action_slot=action.slots[0]
        start,end=action.frame_range
        for f in range(count):
            phase=f/(count-1) if key=='Attack' else f/count
            clips.append((action,float(start+(end-start)*phase)))
    bone_shapes={p.custom_shape for o in scene.objects if o.type=='ARMATURE' for p in o.pose.bones if p.custom_shape}
    meshes=[o for o in scene.objects if o.type=='MESH' and not o.hide_render and o not in bone_shapes]
    views=[Vector((0,-1,.7071068)),Vector((0,1,.7071068)),Vector((1,0,.7071068)),Vector((-1,0,.7071068))]
    bases=[]
    for v in views:
        q=(-v).to_track_quat('-Z','Y')
        bases.append(np.array([q@Vector((1,0,0)),q@Vector((0,1,0)),v.normalized()],dtype=np.float64))
    snapshots=[];scale=0
    colors={}
    for action,frame in clips:
        rig.animation_data.action=action
        if action.slots:rig.animation_data.action_slot=action.slots[0]
        scene.frame_set(int(frame),subframe=frame-int(frame))
        bpy.context.view_layer.update()
        graph=bpy.context.evaluated_depsgraph_get()
        parts=[]
        for obj in meshes:
            evaluated=obj.evaluated_get(graph);mesh=evaluated.to_mesh()
            vertices=np.array([evaluated.matrix_world@v.co for v in mesh.vertices],dtype=np.float64)
            faces=[]
            for polygon in mesh.polygons:
                material=mesh.materials[polygon.material_index] if mesh.materials else None
                key=material.name if material else 'default'
                if key not in colors:
                    color=(.6,.6,.6,1)
                    if material:
                        color=tuple(material.diffuse_color)
                        if material.use_nodes:
                            node=next((n for n in material.node_tree.nodes if n.type=='BSDF_PRINCIPLED'),None)
                            if node:color=tuple(node.inputs['Base Color'].default_value)
                    colors[key]=color
                faces.append((list(polygon.vertices),key))
            parts.append((vertices,faces))
            for basis in bases:
                projected=vertices@basis.T
                scale=max(scale,np.abs(projected[:,0]).max()/.44,projected[:,1].max()/.80,-projected[:,1].min()/.08)
            evaluated.to_mesh_clear()
        snapshots.append(parts)
    # All frames use one projection scale and one ground origin: no frame-by-frame recentering.
    grouped={k:([],[]) for k in colors}
    for direction,basis in enumerate(bases):
        for frame,parts in enumerate(snapshots):
            for vertices,faces in parts:
                transformed=vertices@basis.T/scale
                transformed[:,0]+=frame+.5
                transformed[:,1]+=3-direction+.1
                for face,key in faces:
                    verts,polys=grouped[key];base=len(verts)
                    verts.extend(transformed[face].tolist());polys.append(tuple(range(base,base+len(face))))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene=bpy.context.scene
    for key,(verts,faces) in grouped.items():
        mat=bpy.data.materials.new(key);mat.diffuse_color=colors[key];mat.use_nodes=True
        shader=mat.node_tree.nodes.get('Principled BSDF');shader.inputs['Base Color'].default_value=colors[key];shader.inputs['Roughness'].default_value=.8
        mesh=bpy.data.meshes.new(key);mesh.from_pydata(verts,[],faces);mesh.materials.append(mat)
        obj=bpy.data.objects.new(key,mesh);scene.collection.objects.link(obj)
    bpy.ops.object.camera_add(location=(16,2,20))
    camera=bpy.context.object;camera.data.type='ORTHO';camera.data.ortho_scale=32;scene.camera=camera
    scene.world=bpy.data.worlds.new('Sky');scene.world.use_nodes=True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.5,.57,.65,1)
    bpy.ops.object.light_add(type='SUN',rotation=(.4,-.5,-.4));bpy.context.object.data.energy=3
    scene.render.engine='CYCLES';scene.cycles.samples=4;scene.cycles.use_denoising=True
    scene.render.threads_mode='FIXED';scene.render.threads=4
    scene.render.film_transparent=True
    scene.render.resolution_x=CELL*COLS;scene.render.resolution_y=CELL*ROWS;scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='TARGA_RAW';scene.render.image_settings.color_mode='RGBA'
    bpy.ops.render.render()
    tmp=OUT/'sheet.tga';bpy.data.images['Render Result'].save_render(str(tmp),scene=scene)
    raw=tmp.read_bytes();assert raw[2]==2 and raw[16]==32
    pixels=np.frombuffer(raw,dtype=np.uint8,count=CELL*COLS*CELL*ROWS*4,offset=18+raw[0]).reshape(CELL*ROWS,CELL*COLS,4)
    if not raw[17]&32:pixels=pixels[::-1]
    pixels=pixels[:,:,[2,1,0,3]].copy()
    for d in range(4):
        for f in range(29):
            alpha=pixels[d*CELL:(d+1)*CELL,f*CELL:(f+1)*CELL,3]
            assert alpha.max()>128,(path,d,f,'empty')
            assert max(alpha[0].max(),alpha[-1].max(),alpha[:,0].max(),alpha[:,-1].max())<32,(path,d,f,'clipped')
    (OUT/(path.stem+'.rgba')).write_bytes(pixels.tobytes())
    png(OUT/(path.stem+'.png'),pixels)
    print('ANIMATION_SHEET_DONE',path.stem,flush=True)
(OUT/'sheet.tga').unlink(missing_ok=True)
print('ANIMATION_BAKE_COMPLETE',flush=True)
