"""Blender-only asset authoring. Writes exclusively below Resource/Sangeuneul_v01."""
import bpy
import math
import json
import random
from pathlib import Path
from mathutils import Vector, Matrix

ROOT = Path(__file__).resolve().parent.parent / 'Sangeuneul_v01'
for folder in ('Characters', 'Animals', 'Architecture', 'Nature', 'Previews', 'Metadata'):
    (ROOT / folder).mkdir(parents=True, exist_ok=True)
random.seed(217)
TAU = math.tau
FPS = 30
REPORT = {'schema': 1, 'blender': bpy.app.version_string, 'assets': [], 'checks': []}
M = {}
COL = None


def reset():
    global COL, M
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1
    scene.render.fps = FPS
    scene.world = bpy.data.worlds.new('World')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs[0].default_value = (.12, .16, .18, 1)
    scene.world.node_tree.nodes['Background'].inputs[1].default_value = .45
    COL = collection('ASSETS')
    colors = {
        'skin': '#ba8963', 'skin_dark': '#91664f', 'skin_light': '#d2a582',
        'hair': '#202725', 'ink': '#253435', 'ivory': '#d5c8a4', 'linen': '#a99b7c',
        'indigo': '#354d60', 'teal': '#42615a', 'rust': '#8c4935', 'red': '#b44935',
        'ochre': '#b38b48', 'leather': '#614837', 'wood': '#66513c', 'wood_light': '#91714d',
        'wood_dark': '#3f3930', 'plaster': '#b7aa87', 'straw': '#9b8756',
        'tile': '#414b50', 'stone': '#777e76', 'stone_dark': '#4e5b59',
        'moss': '#5e6e44', 'pine': '#354f43', 'leaf': '#62794d', 'grass': '#788551',
        'earth': '#746149', 'earth_dark': '#514e40', 'sand': '#b5a279',
        'water': '#477f80', 'foam': '#a6bcb1', 'pottery': '#584133',
        'metal': '#88928d', 'gold': '#b29a58', 'tiger': '#b88346',
        'fur_white': '#d3c7a6', 'wolf': '#777e78', 'dog': '#a58864', 'deer': '#90704d',
        'flame': '#55b8b5', 'lamp': '#f5bd67',
    }
    M = {k: material(k, v) for k, v in colors.items()}
    return scene


def collection(name):
    c = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(c)
    return c


def material(name, hx):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    rgb = tuple(int(hx[i:i+2], 16) / 255 for i in (1, 3, 5))
    linear = tuple(((c+.055)/1.055)**2.4 if c > .04045 else c/12.92 for c in rgb)
    m.diffuse_color = (*linear, 1)
    bs = m.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value = (*linear, 1)
    bs.inputs['Roughness'].default_value = .87
    if name == 'metal':
        bs.inputs['Metallic'].default_value = .65
        bs.inputs['Roughness'].default_value = .45
    if name == 'water':
        bs.inputs['Roughness'].default_value = .25
    if name in ('flame', 'lamp'):
        bs.inputs['Emission Color'].default_value = (*linear, 1)
        bs.inputs['Emission Strength'].default_value = 1.8
    return m


def move_collection(o):
    for c in list(o.users_collection):
        c.objects.unlink(o)
    COL.objects.link(o)


def finish(o, name, mat):
    o.name = name
    move_collection(o)
    if mat:
        o.data.materials.append(M[mat])
    return o


def mesh(name, verts, faces, mat):
    d = bpy.data.meshes.new(name)
    d.from_pydata(verts, [], faces)
    d.update()
    o = bpy.data.objects.new(name, d)
    COL.objects.link(o)
    if mat:
        d.materials.append(M[mat])
    # Every asset gets a UV layer, even flat-palette assets.
    uv = d.uv_layers.new(name='UVMap')
    for p in d.polygons:
        for li in p.loop_indices:
            v = d.vertices[d.loops[li].vertex_index].co
            uv.data[li].uv = (v.x, v.z)
    return o


def cube(name, loc, scale, mat, bevel=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    finish(o, name, mat)
    if bevel:
        mod = o.modifiers.new('Crafted edges', 'BEVEL')
        mod.width = bevel
        mod.segments = 1
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return o


def ico(name, loc, scale, mat, subdivisions=1):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdivisions, radius=1, location=loc)
    o = bpy.context.object
    o.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return finish(o, name, mat)


def loft(name, rings, mat, n=10, caps=True):
    vs = []
    for x,y,z,rx,ry in rings:
        for j in range(n):
            a = TAU*j/n
            vs.append((x+rx*math.cos(a), y+ry*math.sin(a), z))
    fs = []
    for k in range(len(rings)-1):
        for j in range(n):
            a=k*n+j; b=k*n+(j+1)%n
            fs.append((a,b,b+n,a+n))
    if caps:
        fs.extend([tuple(reversed(range(n))), tuple((len(rings)-1)*n+j for j in range(n))])
    return mesh(name, vs, fs, mat)


def rod(name, a, b, r1, r2, mat, n=8):
    a,b=Vector(a),Vector(b)
    bpy.ops.mesh.primitive_cone_add(vertices=n, radius1=r1, radius2=r2, depth=(b-a).length, location=(a+b)/2)
    o=bpy.context.object
    o.rotation_mode='QUATERNION'
    o.rotation_quaternion=(b-a).to_track_quat('Z','Y')
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return finish(o,name,mat)


def join_parts(name, objects):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects: o.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.object.join()
    o=bpy.context.object
    o.name=name
    bpy.context.scene.cursor.location=(0,0,0)
    bpy.ops.object.origin_set(type='ORIGIN_CURSOR')
    return o


def skin(o, rig, bone, slot):
    # Geometry is stored in armature-local coordinates for interchangeable parts.
    bpy.context.view_layer.objects.active=o
    o.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    vg=o.vertex_groups.new(name=bone)
    vg.add(list(range(len(o.data.vertices))),1,'REPLACE')
    o.parent=rig
    mod=o.modifiers.new('Skin', 'ARMATURE'); mod.object=rig
    o['slot']=slot; o['rig_family']=rig['rig_family']
    o.select_set(False)
    return o


def weighted_tube(name, points, radii, bones, rig, mat, slot, n=8, *, ring_weights=None):
    if ring_weights is not None and len(ring_weights) != len(points):
        raise ValueError("Each tube ring needs one weight mapping")
    # Continuous rings span joints; joint rings use normalized two-bone weights.
    vs=[]; fs=[]; weights=[]
    for i,p in enumerate(points):
        p=Vector(p)
        d=Vector(points[min(i+1,len(points)-1)])-Vector(points[max(0,i-1)])
        q=d.to_track_quat('Z','Y')
        for j in range(n):
            a=TAU*j/n
            vs.append(p+q@Vector((radii[i]*math.cos(a),radii[i]*math.sin(a),0)))
            if ring_weights is not None: weights.append(ring_weights[i])
            elif i==0: weights.append({bones[0]:1})
            elif i==len(points)-1: weights.append({bones[-1]:1})
            else: weights.append({bones[i-1]:.5,bones[min(i,len(bones)-1)]:.5} if bones[i-1]!=bones[min(i,len(bones)-1)] else {bones[i-1]:1})
    for i in range(len(points)-1):
        for j in range(n): fs.append((i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j))
    fs.extend([tuple(reversed(range(n))),tuple((len(points)-1)*n+j for j in range(n))])
    o=mesh(name,vs,fs,mat)
    group_names = set(bones) if ring_weights is None else dict.fromkeys(b for ring in ring_weights for b in ring)
    groups = {b: o.vertex_groups.new(name=b) for b in group_names}
    for i,w in enumerate(weights):
        for b,value in w.items(): groups[b].add([i],value,'REPLACE')
    o.parent=rig; mod=o.modifiers.new('Skin','ARMATURE'); mod.object=rig
    o['slot']=slot; o['rig_family']=rig['rig_family']
    return o


def armature(name, family, specs):
    d=bpy.data.armatures.new(name)
    o=bpy.data.objects.new(name,d); COL.objects.link(o)
    bpy.context.view_layer.objects.active=o; o.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for n,a,b,parent in specs:
        eb=d.edit_bones.new(n); eb.head=a; eb.tail=b
        if parent: eb.parent=d.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT'); o.select_set(False)
    o.show_in_front=True; d.display_type='STICK'
    o['rig_family']=family; o['forward']='-Y'; o['up']='+Z'; o['units']='meters'
    for p in o.pose.bones: p.rotation_mode='QUATERNION'
    return o


def solve_joint(a,b,l1,l2,bend):
    a,b=Vector(a),Vector(b); direction=b-a; distance=direction.length
    direction.normalize(); distance=min(max(distance,1e-4),l1+l2-.0001)
    u=Vector(bend); u-=direction*u.dot(direction); u.normalize()
    x=(distance*distance+l1*l1-l2*l2)/(2*distance)
    return a+direction*x+u*math.sqrt(max(0,l1*l1-x*x))


def set_bone(rig,name,head,tail):
    bone=rig.data.bones[name]
    q=(bone.tail_local-bone.head_local).rotation_difference(Vector(tail)-Vector(head))
    rig.pose.bones[name].matrix=Matrix.Translation(head) @ q.to_matrix().to_4x4() @ bone.matrix_local.to_3x3().to_4x4()
    bpy.context.view_layer.update()


def rest_pose(rig):
    for p in rig.pose.bones:
        p.location=(0,0,0); p.rotation_quaternion=(1,0,0,0); p.scale=(1,1,1)


def bake_action(rig,name,frames,pose_func,loop=True):
    rig.animation_data_create(); rig.animation_data.action=None
    rest_pose(rig)
    for f in range(frames+1):
        bpy.context.scene.frame_set(f+1)
        rest_pose(rig)
        pose_func(f/frames)
        bpy.context.view_layer.update()
        for pb in rig.pose.bones:
            pb.keyframe_insert('location',frame=f+1,group=pb.name)
            pb.keyframe_insert('rotation_quaternion',frame=f+1,group=pb.name)
    act=rig.animation_data.action; act.name=name; act.use_fake_user=True
    act['loop']=loop; act['fps']=FPS; act['root_motion']=False
    slot=rig.animation_data.action_slot
    # Muted NLA tracks preserve every action/slot for export and Blender browsing.
    track=rig.animation_data.nla_tracks.new(); track.name=name
    strip=track.strips.new(name,1,act)
    if hasattr(strip,'action_slot'): strip.action_slot=slot
    track.mute=True
    return act,slot


def foot_path(t,phase,stride,lift,duty):
    u=(t+phase)%1
    if u<duty: return (-stride/2+stride*u/duty,0)
    u=(u-duty)/(1-duty)
    return (stride/2-stride*u,lift*math.sin(math.pi*u))


def animate_human(rig):
    actions=[]
    def pose(t,kind):
        walking=kind in ('Walk','Run')
        run=kind=='Run'; bob=(.018 if run else .007)*(1-math.cos(4*math.pi*t)) if walking else .004*math.sin(TAU*t)
        shift=Vector((0,0,bob))
        for name in ('pelvis','spine','chest','neck','head'):
            b=rig.data.bones[name]; set_bone(rig,name,b.head_local+shift,b.tail_local+shift)
        bpy.context.view_layer.update()
        for side,s in (('L',1),('R',-1)):
            hip=Vector((s*.105,0,.91))+shift
            y,z=foot_path(t,0 if s==1 else .5,.65 if run else .34,.17 if run else .065,.42 if run else .62) if walking else (0,0)
            ankle=Vector((s*.105,y,.105+z))
            knee=solve_joint(hip,ankle,.405,.405,(0,-1,0))
            set_bone(rig,'thigh.'+side,hip,knee)
            set_bone(rig,'shin.'+side,knee,ankle)
            set_bone(rig,'foot.'+side,ankle,ankle+Vector((0,-.16,-.045)))
            shoulder=Vector((s*.205,0,1.43))+shift
            swing=math.sin(TAU*t+(math.pi if s==1 else 0))*(.62 if run else .32) if walking else 0
            elbow=shoulder+Vector((s*.065,.29*math.sin(swing),-.29*math.cos(swing)))
            hand=elbow+Vector((s*.025,-(.18 if run else .04),-(.17 if run else .245)))
            if kind in ('Attack_Slash','Cast_Talisman') and s==1:
                a=math.sin(math.pi*t)
                elbow=shoulder+Vector((.12,-.20*a,-.25+.22*a))
                hand=elbow+Vector((.03-.3*math.sin(TAU*t)*a,-.10-.21*a,-.2+.3*a))
            if kind=='Work':
                a=.5+.5*math.sin(TAU*t)
                elbow=shoulder+Vector((s*.03,-.18,-.22))
                hand=elbow+Vector((s*.02,-.20,-.10+.08*a))
            if kind=='Carry':
                elbow=shoulder+Vector((s*.04,.08,-.29))
                hand=elbow+Vector((s*.015,-.20,.03))
            set_bone(rig,'upper_arm.'+side,shoulder,elbow)
            set_bone(rig,'forearm.'+side,elbow,hand)
            set_bone(rig,'hand.'+side,hand,hand+Vector((0,-.02,-.11)))
        if kind.startswith('Turn'):
            sign=1 if 'Left' in kind else -1
            # Torso anticipation is an additive local yaw; root yaw supplied by controller.
            rig.pose.bones['pelvis'].rotation_quaternion=Vector((0,1,0)).rotation_difference(Vector((sign*.20*math.sin(math.pi*t),1,0)))
        if kind=='Dodge':
            rig.pose.bones['root'].location.y=.04*math.sin(math.pi*t)
            rig.pose.bones['root'].location.z=-.10*math.sin(math.pi*t)
    for name,n,loop in [('Idle',60,True),('Walk',32,True),('Run',22,True),('Turn_Left',24,False),('Turn_Right',24,False),('Attack_Slash',30,False),('Cast_Talisman',36,False),('Dodge',20,False),('Work',48,True),('Carry',60,True)]:
        actions.append(bake_action(rig,'HUM_'+name,n,lambda t,k=name:pose(t,k),loop))
    actions.append(bake_action(rig,'HUM_Neutral',1,lambda t:pose(0,'Neutral'),True))
    actions.append(bake_action(rig,'HUM_Bind_A',1,lambda t:None,True))
    rig.animation_data.action=actions[0][0]; rig.animation_data.action_slot=actions[0][1]
    bpy.context.scene.frame_set(1)
    return actions


def studio(target,span,path):
    global COL
    prior=COL; COL=collection('PREVIEW_STUDIO')
    ground=cube('PreviewGround',(target[0],target[1],-.06),(span*3,span*3,.1),'earth_dark')
    bpy.ops.object.camera_add(location=Vector(target)+Vector((1.1,-1.65,1.1))*span)
    cam=bpy.context.object; move_collection(cam)
    cam.rotation_euler=(Vector(target)-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.type='ORTHO'; cam.data.ortho_scale=span
    scene=bpy.context.scene; scene.camera=cam
    for loc,power,size in [((0,-3,6),1700,5),((4,2,4),1100,4),((-4,0,3),700,4)]:
        bpy.ops.object.light_add(type='AREA',location=Vector(target)+Vector(loc))
        light=bpy.context.object; move_collection(light); light.data.energy=power; light.data.shape='DISK'; light.data.size=size
        light.rotation_euler=(Vector(target)-light.location).to_track_quat('-Z','Y').to_euler()
    scene.render.engine='CYCLES'; scene.cycles.samples=24
    scene.cycles.use_denoising=True
    scene.render.resolution_x=1600; scene.render.resolution_y=1100; scene.render.resolution_percentage=100
    scene.view_settings.view_transform='AgX'
    scene.render.image_settings.file_format='PNG'; scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)
    COL=prior


def export_glb(path,objects,animations=False):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects:
        o.hide_set(False); o.hide_viewport=False; o.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    bpy.ops.export_scene.gltf(filepath=str(path),export_format='GLB',use_selection=True,export_animations=animations,export_animation_mode='ACTIONS',export_force_sampling=True,export_frame_range=False,export_apply=False,export_yup=True,export_materials='EXPORT')


def check_meshes(label,objects,rig=None):
    triangles=0; vertices=0
    for o in objects:
        if o.type!='MESH': continue
        o.data.calc_loop_triangles(); triangles+=len(o.data.loop_triangles); vertices+=len(o.data.vertices)
        if rig:
            for v in o.data.vertices:
                total=sum(g.weight for g in v.groups)
                if abs(total-1)>1e-4: raise RuntimeError('Invalid weight '+o.name)
            assert all(g.name in rig.data.bones for g in o.vertex_groups)
    REPORT['assets'].append({'name':label,'triangles':triangles,'vertices':vertices,'meshes':len(objects)})


def save(path):
    bpy.context.scene.frame_set(1)
    bpy.ops.wm.save_as_mainfile(filepath=str(path))


def humans():
    global COL
    reset(); COL=collection('HUMAN_MODULAR_PARTS')
    specs=[('root',(0,0,0),(0,0,.15),None),('pelvis',(0,0,.91),(0,0,1.06),'root'),('spine',(0,0,1.06),(0,0,1.25),'pelvis'),('chest',(0,0,1.25),(0,0,1.43),'spine'),('neck',(0,0,1.43),(0,0,1.543),'chest'),('head',(0,0,1.543),(0,0,1.8),'neck')]
    for side,s in [('L',1),('R',-1)]:
        specs += [('thigh.'+side,(s*.105,0,.91),(s*.105,-.035,.505),'pelvis'),('shin.'+side,(s*.105,-.035,.505),(s*.105,0,.105),'thigh.'+side),('foot.'+side,(s*.105,0,.105),(s*.105,-.16,.06),'shin.'+side),('upper_arm.'+side,(s*.205,0,1.43),(s*.37,0,1.18),'chest'),('forearm.'+side,(s*.37,0,1.18),(s*.48,0,.94),'upper_arm.'+side),('hand.'+side,(s*.48,0,.94),(s*.50,0,.83),'forearm.'+side)]
    rig=armature('HUM_Rig_v1','human_v1',specs)
    parts={}
    def add(key,objs): parts[key]=objs; return objs
    for headname,rx,chin in [('Head_Oval',.096,.073),('Head_Broad',.108,.083),('Head_Slim',.09,.064)]:
        objs=[loft(headname,[(0,0,1.543,chin,.067),(0,0,1.59,rx,.079),(0,.006,1.70,rx,.085),(0,.012,1.77,rx*.82,.07),(0,.012,1.8,.035,.04)],'skin',12)]
        for s in (-1,1):
            objs.append(ico('Ear',(s*(rx+.004),0,1.665),(.017,.024,.035),'skin'))
            objs.append(ico('Eye',(s*.039,-.076,1.687),(.013,.008,.009),'hair'))
            objs.append(cube('Brow',(s*.04,-.076,1.707),(.036,.008,.007),'hair'))
        objs.append(ico('Nose',(0,-.084,1.66),(.019,.023,.03),'skin'))
        objs.append(cube('Mouth',(0,-.072,1.614),(.034,.008,.006),'rust'))
        add(headname,[skin(join_parts(headname,objs),rig,'head','head')])
    add('Hair_Topknot',[skin(join_parts('Hair_Topknot',[ico('HairCap',(0,.018,1.758),(.101,.088,.066),'hair',2),ico('Topknot',(0,.025,1.831),(.039,.039,.046),'hair')]),rig,'head','hair')])
    add('Hair_Bun',[skin(join_parts('Hair_Bun',[ico('HairCap',(0,.022,1.76),(.103,.087,.059),'hair',2),ico('Bun',(0,.10,1.68),(.055,.041,.045),'hair')]),rig,'head','hair')])
    add('Hair_Short',[skin(ico('Hair_Short',(0,.018,1.76),(.103,.087,.054),'hair',2),rig,'head','hair')])
    add('Hat_Gat',[skin(join_parts('Hat_Gat',[rod('Brim',(0,0,1.79),(0,0,1.805),.23,.23,'ink',16),rod('Crown',(0,0,1.8),(0,0,1.98),.105,.08,'ink',12)]),rig,'head','hat')])
    core=[]
    core.append(skin(rod('Neck',(0,0,1.42),(0,0,1.56),.05,.05,'skin'),rig,'neck','neck'))
    for side,s in [('L',1),('R',-1)]:
        thigh, shin = 'thigh.'+side, 'shin.'+side
        hip = (s*.105, 0, .94)
        knee = (s*.105, -.035, .505)
        ankle = (s*.105, 0, .13)
        # Extra rings follow the original taper; only their skin weights change.
        points = [hip, Vector(hip).lerp(Vector(knee), .23), Vector(hip).lerp(Vector(knee), .51), knee, ankle]
        radii = [.11, .11 - .02*.23, .11 - .02*.51, .09, .057]
        core.append(weighted_tube(
            'Pants_'+side, points, radii, [thigh, shin], rig, 'linen', 'legs',
            ring_weights=[
                {'pelvis': .8, thigh: .2},
                {'pelvis': .5, thigh: .5},
                {thigh: 1},
                {thigh: .5, shin: .5},
                {shin: 1},
            ],
        ))
        core.append(skin(ico('Shoe_'+side,(s*.105,-.064,.065),(.074,.15,.065),'ink',2),rig,'foot.'+side,'feet'))
        core.append(skin(ico('Hand_'+side,(s*.49,-.005,.885),(.043,.035,.066),'skin',2),rig,'hand.'+side,'hands'))
    add('Body_Common',core)
    for name,mat in [('Outfit_Indigo','indigo'),('Outfit_Hemp','linen'),('Outfit_Moss','teal'),('Outfit_Rust','rust'),('Outfit_Monk','stone')]:
        o=loft(name,[(0,0,.85,.23,.14),(0,0,1.05,.19,.125),(0,0,1.26,.205,.12),(0,0,1.41,.22,.11)],mat,12)
        # Torso rings blend through pelvis/spine/chest.
        o.parent=rig; mod=o.modifiers.new('Skin','ARMATURE'); mod.object=rig; o['slot']='outfit'; o['rig_family']='human_v1'
        for i,b in enumerate(['pelvis','spine','chest']): o.vertex_groups.new(name=b)
        for v in o.data.vertices:
            z=v.co.z
            if z<=1.05: w={'pelvis':1}
            elif z<1.26: w={'spine':.6,'chest':.4}
            else: w={'chest':1}
            for b,val in w.items(): o.vertex_groups[b].add([v.index],val,'REPLACE')
        outfit=[o]
        for side,s in [('L',1),('R',-1)]:
            outfit.append(weighted_tube(name+'_Sleeve_'+side,[(s*.205,0,1.43),(s*.37,0,1.18),(s*.475,0,.96)],[.112,.10,.07],['upper_arm.'+side,'forearm.'+side],rig,mat,'outfit'))
        # Crossed ivory collar, belt: overlapping plackets, no Western armor.
        collar=[]
        for a,b in [((-.075,-.115,1.435),(.10,-.136,1.22)),((.075,-.115,1.435),(-.025,-.126,1.31))]: collar.append(rod('Collar',a,b,.022,.022,'ivory',4))
        outfit.append(skin(join_parts(name+'_Collar',collar),rig,'chest','outfit'))
        outfit.append(skin(loft(name+'_Belt',[(0,0,1.045,.199,.136),(0,0,1.095,.199,.136)],'leather',12),rig,'pelvis','outfit'))
        add(name,outfit)
    sword=[rod('Grip',(.50,0,.94),(.50,0,.76),.025,.024,'leather'),cube('Guard',(.50,0,.76),(.16,.035,.024),'metal'),rod('Blade',(.50,0,.75),(.50,0,.12),.032,.003,'metal',4)]
    add('Prop_Sword',[skin(join_parts('Prop_Sword',sword),rig,'hand.L','weapon')])
    tal=cube('Prop_Talisman',(-.49,-.045,.83),(.075,.008,.17),'ivory')
    glyph=[]
    for i in range(4): glyph.append(cube('SealMark',(-.49+(.009 if i%2 else -.009),-.051,.78+i*.03),(.04,.006,.008),'red'))
    add('Prop_Talisman',[skin(join_parts('Prop_Talisman',[tal]+glyph),rig,'hand.R','offhand')])
    basket=loft('BackBasket',[(0,.21,.98,.15,.09),(0,.24,1.37,.19,.14)],'straw',10)
    add('Prop_Basket',[skin(basket,rig,'chest','back')])
    axe=join_parts('Prop_Axe',[rod('AxeHandle',(.50,0,.9),(.50,0,.3),.018,.018,'wood_light'),cube('AxeHead',(.56,0,.35),(.20,.045,.11),'metal',.012)])
    add('Prop_Axe',[skin(axe,rig,'hand.L','weapon')])
    actions=animate_human(rig)
    presets=[('PLAYER','퇴마사','Head_Oval','Hair_Topknot','Outfit_Indigo',['Hat_Gat','Prop_Sword','Prop_Talisman'])]
    npc=[('ELDER','만석','Hemp'),('HERBALIST','연화','Moss'),('FARMER','돌쇠','Hemp'),('PEDDLER','덕수','Rust'),('WOODCUTTER','길상','Hemp'),('MONK','혜담','Monk'),('YUNJAE','윤재','Hemp'),('INNKEEPER','옥분','Rust'),('SMITH','덕봉','Indigo'),('POTTER','순덕','Hemp'),('WEAVER','막례','Moss'),('GRAIN_MERCHANT','창수','Hemp'),('CLOTH_MERCHANT','미연','Rust'),('PORTER','두칠','Hemp'),('HUNTER','무진','Moss'),('FISHER','복남','Hemp'),('SCHOLAR','문서방','Indigo'),('GUARD_CAPTAIN','강필','Indigo'),('GUARD','석구','Indigo'),('SHAMAN','월선','Rust'),('TEMPLE_MONK','도윤','Monk'),('BANDIT_LEADER','독수','Rust'),('BANDIT_SCOUT','칠복','Moss'),('BANDIT_DESERTER','만돌','Hemp'),('HOARDER','장두','Indigo'),('GRAVE_ROBBER','흑노','Moss')]
    for i,(id,label,outfit) in enumerate(npc):
        hair='Hair_Bun' if id in ('HERBALIST','INNKEEPER','POTTER','WEAVER','CLOTH_MERCHANT','SHAMAN') else 'Hair_Topknot'
        extras=['Prop_Basket'] if id in ('HERBALIST','PEDDLER','PORTER') else []
        if id in ('WOODCUTTER','YUNJAE','SMITH'): extras=['Prop_Axe']
        if id in ('GUARD','GUARD_CAPTAIN','BANDIT_LEADER','BANDIT_SCOUT'): extras=['Prop_Sword']
        if id in ('ELDER','SCHOLAR'): extras+=['Hat_Gat']
        if outfit=='Monk': hair=None
        presets.append(('NPC_'+id,label,['Head_Oval','Head_Broad','Head_Slim'][i%3],hair,'Outfit_'+outfit,extras))
    allparts=[o for arr in parts.values() for o in arr]
    metadata=[]
    for id,label,head,hair,outfit,extras in presets:
        keys=['Body_Common',head,outfit]+([hair] if hair else [])+extras
        selected=[o for k in keys for o in parts[k]]
        for o in allparts: o.hide_render=o not in selected; o.hide_set(o not in selected)
        check_meshes(id,selected,rig)
        export_glb(ROOT/'Characters'/(id+'.glb'),[rig]+selected,True)
        metadata.append({'id':id,'name_ko':label,'parts':keys,'rig':'human_v1'})
    (ROOT/'Metadata'/'human_presets.json').write_text(json.dumps(metadata,ensure_ascii=False,indent=2),encoding='utf8')
    # Hero is visible by default; all interchangeable parts remain in the .blend library.
    hero_keys=['Body_Common','Head_Oval','Hair_Topknot','Outfit_Indigo','Hat_Gat','Prop_Sword','Prop_Talisman']
    hero=[o for k in hero_keys for o in parts[k]]
    for o in allparts: o.hide_render=o not in hero; o.hide_set(o not in hero)
    # Static gallery copies demonstrate combinations without modifying library coordinates.
    COL=collection('PREVIEW_LINEUP')
    for idx,preset in enumerate([presets[0],presets[2],presets[4],presets[6],presets[9]]):
        _,_,head,hair,outfit,extras=preset
        keys=['Body_Common',head,outfit]+([hair] if hair else [])+extras
        deps=bpy.context.evaluated_depsgraph_get()
        for src in [o for k in keys for o in parts[k]]:
            data=bpy.data.meshes.new_from_object(src.evaluated_get(deps))
            ob=bpy.data.objects.new('DISPLAY_'+src.name,data); COL.objects.link(ob)
            ob.location=(idx*1.05-2.1,0,0)
    for o in allparts: o.hide_render=True
    studio((0,0,1),6.5,ROOT/'Previews'/'01_humans.png')
    for c in bpy.data.collections:
        if c.name.startswith('PREVIEW_'): c.hide_render=True; c.hide_viewport=True
    for o in allparts: o.hide_render=o not in hero; o.hide_set(o not in hero)
    bpy.context.scene['parts_note']='Choose one Head, Hair, Outfit; Body_Common required. Hide alternate parts before export.'
    save(ROOT/'Characters'/'Human_Modular.blend')


def animals():
    global COL
    reset(); library=[]; records=[]
    configs=[('Tiger','felid_v1','tiger',1.0,.95,.42),('Wolf','canid_v1','wolf',.94,.90,.32),('VillageDog','canid_v1','dog',.72,.68,.26),('Stag','cervid_v1','deer',1.0,1.12,.34),('Doe','cervid_v1','deer',.87,1.00,.29),('Hare','lagomorph_v1','wolf',.45,.38,.18),('WildBoar','suid_v1','wolf',.85,.65,.34)]
    for index,(name,family,fur,length,height,width) in enumerate(configs):
        COL=collection('ANIMAL_'+name)
        front=-length*.43; back=length*.43
        specs=[('root',(0,0,0),(0,0,.15),None),('body',(0,back,height),(0,front,height),'root'),('neck',(0,front,height),(0,front-.24,height+.25),'body'),('head',(0,front-.24,height+.25),(0,front-.48,height+.22),'neck'),('tail.01',(0,back,height),(0,back+.25,height-.08),'body'),('tail.02',(0,back+.25,height-.08),(0,back+.50,height-.25),'tail.01')]
        legs={}
        for region,y in [('front',front),('hind',back)]:
            for side,s in [('L',1),('R',-1)]:
                x=s*width*.65; hip=Vector((x,y,height-.06))
                knee=Vector((x,y+(.06 if region=='front' else -.20),height*.60))
                hock=Vector((x,y+(.04 if region=='front' else .18),height*.29))
                paw=Vector((x,y,.09))
                prefix=region+'.'+side
                specs += [(prefix+'.upper',hip,knee,'body'),(prefix+'.lower',knee,hock,prefix+'.upper'),(prefix+'.digit',hock,paw,prefix+'.lower'),(prefix+'.paw',paw,paw+Vector((0,-.14,-.03)),prefix+'.digit')]
                legs[prefix]=(hip,knee,hock,paw)
        rig=armature(name+'_Rig',family,specs); objs=[]
        def add(o,bone,slot): objs.append(skin(o,rig,bone,slot)); return o
        add(ico(name+'_Torso',(0,0,height), (width,length*.66,height*.31),fur,2),'body','torso')
        add(ico(name+'_Chest',(0,front,height-.07),(width*.82,.26,height*.36),fur,2),'body','torso')
        add(rod(name+'_Neck',(0,front,height),(0,front-.24,height+.25),width*.61,width*.49,fur,9),'neck','neck')
        hc=Vector((0,front-.3,height+.26))
        add(ico(name+'_Head',hc,(width*.61,.22,.19),fur,2),'head','head')
        snout=.26 if name=='WildBoar' else .07 if name=='Hare' else .20 if family!='felid_v1' else .12
        add(ico(name+'_Muzzle',hc+Vector((0,-.19,-.065)),(width*.34,snout,.085),'fur_white',1),'head','muzzle')
        add(ico(name+'_Nose',hc+Vector((0,-.19-snout*.8,-.045)),(.048,.034,.035),'hair',1),'head','muzzle')
        for s in [-1,1]:
            add(ico(name+'_Eye',hc+Vector((s*width*.46,-.12,.045)),(.021,.028,.021),'hair',2),'head','head')
            ear=hc+Vector((s*width*.43,.03,.19))
            add(ico(name+'_Ear',ear,(.075,.048,.28 if name=='Hare' else .09 if family=='felid_v1' else .16),fur,1),'head','ears')
            add(ico(name+'_EarInner',ear+Vector((0,-.034,.015)),(.04,.018,.21 if name=='Hare' else .055 if family=='felid_v1' else .10),'rust',1),'head','ears')
        for prefix,(hip,knee,hock,paw) in legs.items():
            objs.append(weighted_tube(name+'_'+prefix,[hip,knee,hock,paw],[.13 if family=='felid_v1' else .10,.085,.045,.04],[prefix+'.upper',prefix+'.lower',prefix+'.digit'],rig,fur,'legs'))
            add(ico(name+'_'+prefix+'_Paw',paw+Vector((0,-.04,-.035)),(.075,.12,.06),'hair' if family=='cervid_v1' else fur,1),prefix+'.paw','feet')
            if family=='cervid_v1':
                add(cube(name+'_HoofSplit',(paw.x,paw.y-.075,.065),(.008,.10,.055),'stone_dark'),prefix+'.paw','feet')
        for i in (() if name=='Hare' else (1,2)):
            b=rig.data.bones['tail.0'+str(i)]
            add(rod(name+'_Tail'+str(i),b.head_local,b.tail_local,.045 if i==1 else .035,.03 if i==1 else .008,fur,7),'tail.0'+str(i),'tail')
        if name=='WildBoar':
            for side in (-1,1):
                add(rod('Tusk',hc+Vector((side*.12,-.27,-.08)),hc+Vector((side*.16,-.31,.06)),.028,.003,'ivory',7),'head','tusk')
        if name=='Hare':
            add(ico('Hare_Tail',(0,back+.13,height-.02),(.09,.09,.09),'fur_white',2),'body','tail')
        if name=='Tiger':
            # Raised very slightly over the faceted surface: stripes are skinned geometry.
            for s in (-1,1):
                for k in range(7):
                    y=-.40+k*.135
                    add(ico('Tiger_Stripe',(s*width*.97,y,height+.025),(.015,.032,.17-(abs(y)*.1)),'hair',1),'body','markings')
        if name=='Stag':
            for s in (-1,1):
                base=hc+Vector((s*.10,.03,.16)); tip=base+Vector((s*.17,.08,.55))
                add(rod('Antler_Main',base,tip,.025,.009,'ivory',6),'head','antlers')
                for k in range(3):
                    a=base+(tip-base)*(.25+k*.23)
                    add(rod('Antler_Tine',a,a+Vector((s*.13,-.13,.18)),.017,.003,'ivory',5),'head','antlers')
        actions=[]
        def pose(t,kind):
            moving=kind in ('Walk','Run'); run=kind=='Run'
            hopping=name=='Hare' and moving
            bob=(.10 if run else .055)*max(0,math.sin(TAU*t)) if hopping else ((.04 if family=='cervid_v1' else .025 if run else .008)*math.sin(TAU*t*2) if moving else .005*math.sin(TAU*t))
            offset=Vector((0,0,bob))
            for bname in ('body','neck','head','tail.01','tail.02'):
                b=rig.data.bones[bname]; set_bone(rig,bname,b.head_local+offset,b.tail_local+offset)
            bpy.context.view_layer.update()
            phases={'hind.L':0,'front.L':.25,'hind.R':.5,'front.R':.75}
            if run: phases={'hind.L':0,'hind.R':.12,'front.L':.48,'front.R':.6}
            if run and family=='canid_v1': phases={'hind.L':0,'front.R':0,'hind.R':.5,'front.L':.5}
            if hopping: phases={'hind.L':0,'hind.R':.06,'front.L':.48,'front.R':.54}
            for prefix,(hip,knee,hock,paw) in legs.items():
                dy,dz=foot_path(t,phases[prefix],length*(.80 if hopping else .65 if run else .28 if name=='WildBoar' else .35),(.12 if hopping else .17 if run else .045 if name=='WildBoar' else .065),(.34 if hopping else .43 if run else .72 if name=='Tiger' else .68)) if moving else (0,0)
                p=paw+Vector((0,dy,dz)); h=p+(hock-paw)
                top=hip+offset
                mid=solve_joint(top,h,(knee-hip).length,(hock-knee).length,(0,-1 if prefix.startswith('hind') else 1,0))
                set_bone(rig,prefix+'.upper',top,mid); set_bone(rig,prefix+'.lower',mid,h)
                set_bone(rig,prefix+'.digit',h,p); set_bone(rig,prefix+'.paw',p,p+Vector((0,-.14,-.03)))
            if kind=='Attack':
                rig.pose.bones['neck'].rotation_quaternion=__import__('mathutils').Quaternion((1,0,0),(-.65 if family in ('cervid_v1','suid_v1') else -.30)*math.sin(math.pi*t))
            if kind.startswith('Turn'):
                rig.pose.bones['neck'].rotation_quaternion=__import__('mathutils').Quaternion((0,1,0),(.32 if kind=='Turn_Left' else -.32)*math.sin(math.pi*t))
            if kind=='Graze':
                rig.pose.bones['neck'].rotation_quaternion=__import__('mathutils').Quaternion((1,0,0),-.6*(.5+.5*math.sin(TAU*t)))
        for key,n,loop in [('Idle',60,True),('Walk',36,True),('Run',24,True),('Turn_Left',24,False),('Turn_Right',24,False),('Attack',30,False),('Graze',75,True),('Neutral',1,True)]:
            actions.append(bake_action(rig,name+'_'+key,n,lambda t,k=key:pose(t,k),loop))
        rig.animation_data.action=actions[0][0];rig.animation_data.action_slot=actions[0][1]
        bpy.context.scene.frame_set(1)
        check_meshes(name,objs,rig)
        export_glb(ROOT/'Animals'/(name+'.glb'),[rig]+objs,True)
        records.append({'id':name,'rig_family':family,'compatible_parts':'same species scale only','suggested_role':{'Tiger':'dangerous','Wolf':'dangerous','VillageDog':'gentle','Stag':'neutral','Doe':'gentle','Hare':'gentle','WildBoar':'neutral'}[name]})
        library.append((rig,objs))
    for i,(rig,objs) in enumerate(library): rig.location=((i-2)*1.4,0,0)
    studio((0,0,.8),8,ROOT/'Previews'/'02_animals.png')
    (ROOT/'Metadata'/'animal_presets.json').write_text(json.dumps(records,indent=2),encoding='utf8')
    save(ROOT/'Animals'/'Animal_Library.blend')


def architecture():
    global COL
    reset(); assets=[]
    def asset(name,fn):
        global COL
        COL=collection(name); fn()
        objs=list(COL.objects); ob=join_parts(name,objs)
        ob['grid_m']=.5; ob['pivot']='bottom center'; ob['assembly']='2m wall bay, 2.4m eaves height'
        ob.asset_mark(); assets.append(ob)
        export_glb(ROOT/'Architecture'/(name+'.glb'),[ob])
        check_meshes(name,[ob])
    def wall(window=False):
        for x in (-1,1): cube('Post',(x,0,1.2),(.14,.18,2.4),'wood',.015)
        for z in (.15,2.32): cube('Beam',(0,0,z),(2.1,.18,.14),'wood')
        if not window: cube('Plaster',(0,0,1.23),(1.86,.12,2.1),'plaster',.015)
        else:
            cube('LowWall',(0,0,.55),(1.86,.12,.8),'plaster')
            cube('TopWall',(0,0,2),(1.86,.12,.55),'plaster')
            for x in (-.72,.72): cube('SideWall',(x,0,1.35),(.42,.12,.8),'plaster')
            for x in [-.5,-.25,0,.25,.5]: cube('WindowLattice',(x,-.02,1.35),(.025,.1,.85),'wood_light')
            for z in [1,1.25,1.5,1.75]: cube('WindowLattice',(0,-.02,z),(1.05,.1,.025),'wood_light')
    asset('Wall_Plain_2m',lambda:wall(False)); asset('Wall_Window_2m',lambda:wall(True))
    def doorway():
        for x in (-1,1): cube('Post',(x,0,1.2),(.14,.18,2.4),'wood')
        cube('Lintel',(0,0,2.23),(2,.18,.30),'wood')
        for x in (-.78,.78): cube('Side',(x,0,1.1),(.30,.12,2.1),'plaster')
    asset('Wall_DoorFrame_2m',doorway)
    asset('Door_Leaf',lambda:[cube('Door',(0,0,1),(.98,.09,2),'wood_light',.01),cube('Crossbrace',(0,-.065,.5),(.98,.04,.09),'wood_dark'),cube('Crossbrace',(0,-.065,1.5),(.98,.04,.09),'wood_dark'),ico('Knob',(.36,-.09,1),(.04,.04,.04),'metal')])
    asset('Floor_2x2m',lambda:[cube('Plank',(-.875+i*.25,0,.08),(.24,2,.16),'wood_light') for i in range(8)])
    asset('Foundation_2x2m',lambda:cube('Foundation',(0,0,.2),(2,2,.4),'stone',.07))
    def roof(mat):
        mesh('Roof',[(-1.25,-1.25,0),(1.25,-1.25,0),(-1.25,0,.85),(1.25,0,.85),(-1.25,1.25,0),(1.25,1.25,0)],[(0,1,3,2),(2,3,5,4)],mat)
        for s in (-1,1):
            for i in range(11):
                x=-1.2+i*.24
                rod('RoofRib',(x,s*1.25,.02),(x,0,.88),.045,.04,mat,6)
        rod('Ridge',(-1.3,0,.88),(1.3,0,.88),.10,.10,mat,8)
    asset('Roof_Tile_2m',lambda:roof('tile')); asset('Roof_Thatch_2m',lambda:roof('straw'))
    def fence():
        for x in (-1,1): cube('FencePost',(x,0,.55),(.1,.1,1.1),'wood')
        for z in (.35,.8): cube('FenceRail',(0,0,z),(2.1,.08,.09),'wood_light')
    asset('Fence_2m',fence)
    asset('Table',lambda:[cube('Top',(0,0,.67),(1,.65,.09),'wood_light',.015)]+[cube('Leg',(x,y,.32),(.075,.075,.64),'wood') for x in (-.4,.4) for y in (-.24,.24)])
    asset('Stool',lambda:[cube('Seat',(0,0,.4),(.45,.38,.07),'wood_light')]+[cube('Leg',(x,y,.19),(.055,.055,.38),'wood') for x in (-.16,.16) for y in (-.12,.12)])
    def pot():
        loft('Onggi',[(0,0,0,.16,.16),(0,0,.12,.23,.23),(0,0,.4,.28,.28),(0,0,.57,.20,.20),(0,0,.62,.19,.19),(0,0,.62,.15,.15),(0,0,.50,.14,.14)],'pottery',12,False)
    asset('Onggi_Jar',pot)
    asset('Water_Bucket',lambda:loft('Bucket',[(0,0,0,.16,.16),(0,0,.36,.20,.20),(0,0,.36,.17,.17),(0,0,.04,.13,.13)],'wood_light',10,False))
    asset('Rice_Sack',lambda:ico('Sack',(0,0,.27),(.25,.19,.3),'linen',2))
    asset('Firewood',lambda:[rod('Log',(-.4,y,.1+z),(.4,y,.1+z),.09,.08,'wood',7) for z in (0,.16) for y in (-.15,.05,.25)])
    asset('Lantern',lambda:[cube('LanternBody',(0,0,.3),(.25,.25,.4),'lamp'),cube('Cap',(0,0,.53),(.34,.34,.06),'wood_dark'),cube('Base',(0,0,.07),(.30,.30,.05),'wood_dark')]+[cube('Frame',(x,y,.3),(.025,.025,.45),'wood') for x in (-.125,.125) for y in (-.125,.125)])
    def jangseung():
        rod('Jangseung',(0,0,0),(0,0,1.8),.18,.14,'wood',7)
        for x in (-.07,.07): cube('Eyes',(x,-.14,1.52),(.055,.035,.07),'ivory')
        cube('Nose',(0,-.18,1.36),(.05,.09,.17),'wood_light')
        cube('Mouth',(0,-.155,1.17),(.17,.03,.07),'ink')
        cube('Talisman',(0,-.175,.88),(.15,.012,.32),'ivory')
        for z in (.78,.86,.94): cube('InkSeal',(0,-.185,z),(.09,.008,.018),'red')
    asset('Jangseung_Seal',jangseung)
    asset('Seal_Stone',lambda:[ico('Stone',(0,0,.4),(.45,.32,.55),'stone',1),cube('Talisman',(0,-.29,.53),(.18,.015,.32),'ivory'),cube('SealMark',(0,-.305,.53),(.08,.01,.20),'red')])
    asset('Water_Channel_2m',lambda:[cube('Bed',(0,0,.06),(1,2,.12),'stone_dark')]+[cube('Bank',(x,0,.24),(.18,2,.45),'stone',.035) for x in (-.5,.5)])
    asset('Shrine_Altar',lambda:[cube('Altar',(0,0,.35),(1.3,.7,.7),'stone',.05),cube('Slab',(0,0,.74),(1.45,.85,.12),'stone_dark')])
    # Each library item has local origin; display placement only in this library scene.
    for i,o in enumerate(assets): o.location=((i%5)*3,(i//5)*3,0)
    studio((6,5,0.8),19,ROOT/'Previews'/'03_architecture.png')
    save(ROOT/'Architecture'/'Architecture_Library.blend')
    # Separate assembled house example reuses source meshes, demonstrating the grid.
    reset(); COL=collection('ASSEMBLED_HOUSE')
    with bpy.data.libraries.load(str(ROOT/'Architecture'/'Architecture_Library.blend')) as (src,dst):
        dst.objects=[n for n in src.objects if n in ('Wall_Plain_2m','Wall_Window_2m','Wall_DoorFrame_2m','Door_Leaf','Floor_2x2m','Roof_Thatch_2m','Foundation_2x2m')]
    base={o.name:o for o in dst.objects if o}
    def inst(key,loc,angle=0):
        o=base[key].copy(); o.data=base[key].data; COL.objects.link(o); o.location=loc; o.rotation_euler.z=angle; return o
    for x in (-1,1):
        for y in (-1,1):
            inst('Foundation_2x2m',(x,y,0)); inst('Floor_2x2m',(x,y,.4))
    for x in (-1,1):
        inst('Wall_Window_2m' if x==-1 else 'Wall_DoorFrame_2m',(x,-2,.56))
        inst('Wall_Plain_2m',(x,2,.56))
        inst('Roof_Thatch_2m',(x,-1,2.96));inst('Roof_Thatch_2m',(x,1,2.96))
    for x in (-2,2):
        for y in (-1,1): inst('Wall_Window_2m',(x,y,.56),math.pi/2)
    inst('Door_Leaf',(1,-2,.56))
    export_glb(ROOT/'Architecture'/'Example_House.glb',list(COL.objects))
    studio((0,0,1.5),7.5,ROOT/'Previews'/'04_house.png')
    save(ROOT/'Architecture'/'Example_House.blend')


def nature():
    global COL
    reset(); assets=[]
    def asset(name,fn):
        global COL
        COL=collection(name); fn(); o=join_parts(name,list(COL.objects)); o.asset_mark()
        export_glb(ROOT/'Nature'/(name+'.glb'),[o]); check_meshes(name,[o]); assets.append(o)
    def pine():
        rod('Trunk',(0,0,0),(.12,.03,2.5),.13,.045,'wood',8)
        for k in range(4):
            z=1+k*.45; r=.90-k*.17
            rod('Needles',(.08,0,z),(.1,0,z+.9),r,.03,'pine',9)
        for s in (-1,1): rod('Branch',(0,0,1.1),(s*.65,.08,1.65),.05,.015,'wood',7)
    asset('Pine_A',pine)
    def tree():
        rod('Trunk',(0,0,0),(0,0,2),.16,.06,'wood',7)
        for x,y,z in [(-.6,0,2.2),(.5,.1,2.4),(0,.5,2.6),(0,-.4,2.7)]:
            rod('Branch',(0,0,1),(x,y,z),.075,.025,'wood',6)
            ico('Leaves',(x,y,z),(.75,.65,.7),'leaf',1)
    asset('Broadleaf_A',tree)
    def dead():
        rod('DeadTrunk',(0,0,0),(.15,0,2.4),.15,.025,'wood_dark',7)
        for s in (-1,1):
            rod('DeadLimb',(0,0,1),(.7*s,.1,1.9),.065,.018,'wood_dark',6)
            rod('DeadTwig',(.5*s,.07,1.65),(.6*s,-.2,2.2),.025,.004,'wood_dark',5)
    asset('DeadTree_A',dead)
    asset('Bush_A',lambda:[ico('Bush',(x,y,z),(.42,.36,.4),'leaf',1) for x,y,z in [(-.3,0,.35),(.3,0,.3),(0,.2,.55)]])
    def grass():
        for i in range(16):
            x=random.uniform(-.35,.35); y=random.uniform(-.35,.35); h=random.uniform(.18,.45)
            mesh('Blade',[(x-.035,y,0),(x+.035,y,0),(x+.07,y+.04,h),(x,y+.01,h*.6)],[(0,1,2,3)],'grass')
    asset('Grass_Clump',grass)
    def reeds():
        for i in range(9):
            x=random.uniform(-.25,.25);y=random.uniform(-.25,.25);h=random.uniform(.55,.9)
            rod('Reed',(x,y,0),(x+.05,y,h),.012,.005,'straw',5)
            rod('SeedHead',(x+.05,y,h),(x+.05,y,h+.12),.025,.015,'earth_dark',6)
    asset('River_Reeds',reeds)
    asset('Herb_Patch',lambda:[ico('Herb',(math.cos(i)*.15,math.sin(i)*.15,.12),(.17,.06,.09),'teal',1) for i in range(8)])
    for k in range(3):
        asset('Rock_'+str(k+1),lambda k=k:ico('Rock',(0,0,.23+k*.12),(.55+k*.12,.4,.35+k*.12),'stone',1))
    asset('Ground_Earth_2m',lambda:cube('Ground',(0,0,-.08),(2,2,.16),'earth'))
    asset('Ground_Moss_2m',lambda:cube('Ground',(0,0,-.08),(2,2,.16),'moss'))
    asset('Ground_Sand_2m',lambda:cube('Ground',(0,0,-.08),(2,2,.16),'sand'))
    def river(curve=False):
        vs=[]
        for i in range(9):
            y=-1+i*.25; center=.35*math.sin((y+1)*math.pi/2) if curve else 0
            for x in (-.55,.55): vs.append((x+center,y,.015))
        mesh('Water',vs,[(2*i,2*i+1,2*i+3,2*i+2) for i in range(8)],'water')
        for s in (-1,1):
            for i in range(8):
                y=-.875+i*.25; x=s*.68+(.35*math.sin((y+1)*math.pi/2) if curve else 0)
                ico('BankRock',(x,y,.04),(.17,.2,.13),'stone',1)
    asset('River_Straight_2m',lambda:river(False));asset('River_Bend_2m',lambda:river(True))
    # Portable tile textures: small seamless low-frequency palette variation.
    texture_dir=ROOT/'Nature'/'Textures'; texture_dir.mkdir(exist_ok=True)
    for name in ('earth','moss','sand','stone','water','wood','straw'):
        m=M[name]; base=m.diffuse_color[:3]; image=bpy.data.images.new(name+'_tile',width=128,height=128)
        pixels=[]
        for y in range(128):
            for x in range(128):
                n=.93+.04*math.sin(TAU*x/128)*math.sin(TAU*y/128)+.025*math.cos(TAU*(x*4+y*3)/128)
                pixels.extend([min(1,c*n) for c in base]+[1])
        image.pixels=pixels; image.filepath_raw=str(texture_dir/(name+'_basecolor.png'));image.file_format='PNG';image.save()
        image.pack()
    for i,o in enumerate(assets): o.location=((i%5)*2.5,(i//5)*3,0)
    studio((5,4,1),16,ROOT/'Previews'/'05_nature.png')
    save(ROOT/'Nature'/'Nature_Library.blend')


def metadata():
    transitions={
        'schema':1,'fps':30,'units':'meter','blend_up':'+Z','blend_forward':'-Y','gltf_up':'+Y',
        'humanoid':{'height_without_hair_m':1.8,'head_height_m':.257,'proportion':'7 heads','bind':'HUM_Bind_A','neutral':'HUM_Neutral','rig':'human_v1'},
        'locomotion':{'mode':'in_place','phase_start':'left foot begins stance','walk_to_run':{'duration_seconds':[.12,.20],'phase_sync':'normalized cyclic phase; align left stance event, not raw frame numbers','note':'Contact phases differ between walk and run; blend duration alone does not prevent sliding.'},'idle_to_walk':{'duration_seconds':[.15,.22]},'turn':{'duration_seconds':[.12,.20],'root_yaw':'controller owned','note':'Turn clips are anticipation/weight-shift overlays; apply actor yaw externally. No baked 90-degree root rotation.'},'attack':{'entry_seconds':.10,'exit_seconds':.18,'human_slash':{'anticipation_frames':[1,10],'suggested_contact_frames':[11,18],'recovery_frames':[19,31]},'events_are':'authoring suggestions, not game hit logic'}},
        'gaits':{'human_walk':{'frames':[1,33],'stride_m':.34,'duty':.62,'speed_m_s':.34/(32/30*.62)},'human_run':{'frames':[1,23],'stride_m':.65,'duty':.42,'speed_m_s':.65/(22/30*.42)},'quadruped_walk':{'frames':[1,37],'phase_offsets':{'hind.L':0,'front.L':.25,'hind.R':.5,'front.R':.75},'duty':.68},'quadruped_run':{'frames':[1,25],'phase_offsets':{'hind.L':0,'hind.R':.12,'front.L':.48,'front.R':.6},'duty':.43}},
        'loop_sampling':'last frame duplicates first; do not hold duplicate endpoint twice',
        'compatibility':{'human':'match bone names, rest matrices, units, origin and weights; no independent part scaling','animals':'swap only within same species rig/rest pose; family label does not guarantee retargeting across sizes','architecture':'2m bay, 0.5m grid; meshes exported at local assembly origin'},
        'status':'v01 authored starter pack; runtime blending and collision not tested'
    }
    (ROOT/'Metadata'/'animation_blending.json').write_text(json.dumps(transitions,ensure_ascii=False,indent=2),encoding='utf8')
    (ROOT/'Metadata'/'validation.json').write_text(json.dumps(REPORT,ensure_ascii=False,indent=2),encoding='utf8')


if __name__=='__main__':
    import sys
    stage=sys.argv[sys.argv.index('--')+1] if '--' in sys.argv else 'all'
    for key,fn in [('humans',humans),('animals',animals),('architecture',architecture),('nature',nature)]:
        if stage in ('all',key):
            print('BUILD_STAGE',key,flush=True);fn();print('BUILD_DONE',key,flush=True)
    metadata()
    print('RESOURCE_BUILD_OK',str(ROOT),flush=True)
