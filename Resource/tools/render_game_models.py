from pathlib import Path
import bpy, math, numpy as np
import struct, zlib

def write_png(path, pixels):
    def chunk(kind, data):
        return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)
    h,w,_=pixels.shape
    scan=b"".join(b"\0"+row.tobytes() for row in pixels)
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,6,0,0,0))+chunk(b"IDAT",zlib.compress(scan))+chunk(b"IEND",b""))

from mathutils import Vector
ROOT=Path(__file__).resolve().parents[2]
SOURCE=ROOT/'Resource/Sangeuneul_v01'
OUT=ROOT/'SimpleGame/Assets/Models'
OUT.mkdir(parents=True,exist_ok=True)
files=sorted((SOURCE/'Characters').glob('*.glb'))+[SOURCE/'Animals/Stag.glb',SOURCE/'Architecture/Example_House.glb']
assert len(files)<=32
cell=224
atlas=np.zeros((cell*32,cell*4,4),dtype=np.uint8)
for slot,path in enumerate(files):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(path))
    scene=bpy.context.scene
    for obj in scene.objects:
        if obj.type=='ARMATURE' and obj.animation_data:
            for track in obj.animation_data.nla_tracks: track.mute=True
            action=next((a for a in bpy.data.actions if 'Idle' in a.name),None)
            if action:
                obj.animation_data.action=action
                if action.slots: obj.animation_data.action_slot=action.slots[0]
    scene.frame_set(1)
    meshes=[o for o in scene.objects if o.type=='MESH']
    graph=bpy.context.evaluated_depsgraph_get()
    points=[]
    for obj in meshes:
        evaluated=obj.evaluated_get(graph)
        mesh=evaluated.to_mesh()
        points.extend([evaluated.matrix_world @ v.co for v in mesh.vertices])
        evaluated.to_mesh_clear()
    lo=Vector([min(p[i] for p in points) for i in range(3)])
    hi=Vector([max(p[i] for p in points) for i in range(3)])
    foot=Vector((0,0,lo.z)) if path.parent.name!='Architecture' else Vector(((lo.x+hi.x)/2,(lo.y+hi.y)/2,lo.z))
    directions=[Vector((0,-1,.7071)),Vector((0,1,.7071)),Vector((1,0,.7071)),Vector((-1,0,.7071))]
    if path.parent.name=='Architecture': directions=[Vector((1,-1,.8165))]*4
    rotations=[(-d).to_track_quat('-Z','Y') for d in directions]
    scale=0
    for rot in rotations:
        up=rot@Vector((0,1,0)); right=rot@Vector((1,0,0))
        scale=max(scale,max(abs((p-foot).dot(right)) for p in points)/.44,max((p-foot).dot(up) for p in points)/.79,-min((p-foot).dot(up) for p in points)/.075)
    bpy.ops.object.camera_add()
    cam=bpy.context.object; cam.data.type='ORTHO'; cam.data.ortho_scale=scale; cam.data.clip_end=scale*20
    scene.camera=cam
    scene.world=bpy.data.worlds.new('Sky');scene.world.use_nodes=True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.5,.57,.65,1)
    bpy.ops.object.light_add(type='SUN',rotation=(.6,-.5,-.5));bpy.context.object.data.energy=3
    scene.render.engine='CYCLES';scene.cycles.samples=4;scene.cycles.use_denoising=True
    scene.render.film_transparent=True
    scene.render.resolution_x=scene.render.resolution_y=cell;scene.render.resolution_percentage=100
    scene.render.image_settings.color_mode='RGBA'
    for direction,(view,rot) in enumerate(zip(directions,rotations)):
        target=foot+(rot@Vector((0,1,0)))*(.4*scale)
        cam.location=target+view.normalized()*scale*3;cam.rotation_euler=rot.to_euler()
        bpy.ops.render.render()
        scene.render.image_settings.file_format='TARGA_RAW'
        tmp=OUT/'frame.tga';bpy.data.images['Render Result'].save_render(str(tmp),scene=scene)
        raw=tmp.read_bytes();assert raw[2]==2 and raw[16]==32
        pixels=np.frombuffer(raw,dtype=np.uint8,count=cell*cell*4,offset=18+raw[0]).reshape(cell,cell,4)
        if not raw[17]&32:pixels=pixels[::-1]
        pixels=pixels[:,:,[2,1,0,3]]
        assert pixels[:,:,3].max()>200
        # Normalize authored offsets so every direction shares the runtime foot anchor.
        ys,xs=np.where(pixels[:,:,3]>8)
        crop=pixels[ys.min():ys.max()+1,xs.min():xs.max()+1].astype(np.float32)/255
        height,width=crop.shape[:2]
        factor=min(196/width,184/height)
        w=max(1,int(width*factor));h=max(1,int(height*factor))
        # Bilinear filtering in premultiplied alpha avoids dark transparent edges.
        crop[:,:,:3]*=crop[:,:,3:4]
        xx=np.linspace(0,width-1,w);yy=np.linspace(0,height-1,h)
        x0=xx.astype(int);y0=yy.astype(int)
        x1=np.minimum(x0+1,width-1);y1=np.minimum(y0+1,height-1)
        fx=(xx-x0)[None,:,None];fy=(yy-y0)[:,None,None]
        top=crop[y0[:,None],x0]*(1-fx)+crop[y0[:,None],x1]*fx
        bottom=crop[y1[:,None],x0]*(1-fx)+crop[y1[:,None],x1]*fx
        resized=top*(1-fy)+bottom*fy
        resized[:,:,:3]/=np.maximum(resized[:,:,3:4],1e-8)
        aligned=np.zeros_like(pixels)
        aligned[203-h:203,(224-w)//2:(224-w)//2+w]=np.clip(resized*255,0,255).astype(np.uint8)
        pixels=aligned
        atlas[slot*cell:(slot+1)*cell,direction*cell:(direction+1)*cell]=pixels
        if direction==0:
            write_png(OUT/(path.stem+".png"),pixels)
    print('MODEL_DONE',slot,path.stem,flush=True)
(OUT/'models.rgba').write_bytes(atlas.tobytes())
(OUT/'models.txt').write_text('\n'.join(p.stem for p in files)+'\n',encoding='ascii')
(OUT/'frame.tga').unlink(missing_ok=True)
print('MODEL_ATLAS_COMPLETE',len(files),flush=True)
