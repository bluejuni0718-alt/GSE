"""Author v02 animation sources without overwriting the original v01 assets."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_resources as b
import bpy, math
from mathutils import Vector, Matrix


def smooth(t):
    t=max(0,min(1,t))
    return t*t*(3-2*t)


def human_actions(rig):
    def pose(t, kind):
        walk=kind in ('Walk','Run')
        run=kind=='Run'
        attack=kind=='Attack_Slash'
        bob=(.025 if run else .012)*(1-math.cos(math.tau*t*2)) if walk else 0
        yaw=0
        wrist=Vector((.28,-.10,1.02))
        blade=Vector((0,-.3,-.95))
        if attack:
            if t<.28:
                f=smooth(t/.28)
                wrist=wrist.lerp(Vector((.48,.06,1.64)),f)
                blade=blade.lerp(Vector((.35,.20,.92)),f)
                yaw=-.40*f
            elif t<.56:
                f=smooth((t-.28)/.28)
                wrist=Vector((.48,.06,1.64)).lerp(Vector((-.28,-.48,.91)),f)
                blade=Vector((.35,.20,.92)).lerp(Vector((-.72,-.42,-.55)),f)
                yaw=-.40+.95*f
            else:
                f=smooth((t-.56)/.44)
                wrist=Vector((-.28,-.48,.91)).lerp(wrist,f)
                blade=Vector((-.72,-.42,-.55)).lerp(blade,f)
                yaw=.55*(1-f)
        rot=Matrix.Rotation(yaw,3,'Z')
        shift=Vector((.008*math.sin(math.tau*t) if walk else 0, -.035*math.sin(math.pi*t) if attack else 0,bob))
        for name in ('pelvis','spine','chest','neck','head'):
            bone=rig.data.bones[name]
            b.set_bone(rig,name,rot@bone.head_local+shift,rot@bone.tail_local+shift)
        for side,sign in [('L',1),('R',-1)]:
            hip=rot@Vector((sign*.105,0,.91))+shift
            dy,dz=b.foot_path(t,0 if sign==1 else .5,.65 if run else .46,.14 if run else .085,.42 if run else .62) if walk else (0,0)
            if attack and sign==-1: dy=-.12*math.sin(math.pi*t)
            ankle=Vector((sign*.105,dy,.105+dz))
            knee=b.solve_joint(hip,ankle,.405,.405,(0,-1,0))
            b.set_bone(rig,'thigh.'+side,hip,knee)
            b.set_bone(rig,'shin.'+side,knee,ankle)
            b.set_bone(rig,'foot.'+side,ankle,ankle+Vector((0,-.16,-.045)))
            shoulder=rot@Vector((sign*.205,0,1.43))+shift
            hand=Vector((sign*.28,-dy*.8-.04, .94+(abs(dy)*.22 if walk else 0)))+shift
            hand_direction=Vector((0,-.05,-1))
            if attack and sign==1:
                hand=wrist+shift
                hand_direction=blade.normalized()
            elif attack:
                hand=Vector((-.25,-.24,1.10))+shift
            elbow=b.solve_joint(shoulder,hand,.30,.27,(sign,0,-.25))
            b.set_bone(rig,'upper_arm.'+side,shoulder,elbow)
            b.set_bone(rig,'forearm.'+side,elbow,hand)
            b.set_bone(rig,'hand.'+side,hand,hand+hand_direction*.112)
    actions=[]
    for name,frames,loop in [('Idle',30,True),('Walk',30,True),('Run',24,True),('Attack_Slash',24,False)]:
        actions.append(b.bake_action(rig,'HUM_'+name,frames,lambda t,k=name:pose(t,k),loop))
    rig.animation_data.action=actions[0][0]
    rig.animation_data.action_slot=actions[0][1]
    bpy.context.scene.frame_set(1)
    return actions

b.ROOT=Path(__file__).resolve().parent.parent/'Sangeuneul_Animation_v02'
for folder in ('Characters','Animals','Metadata','Previews'):
    (b.ROOT/folder).mkdir(parents=True,exist_ok=True)
b.animate_human=human_actions
b.studio=lambda *args:None
b.humans()
b.animals()
b.metadata()
import json
metadata = {
    'schema': 2, 'fps': 30, 'forward': '-Y', 'up': '+Z', 'root_motion': False,
    'human': {'idle_frames': [1,31], 'walk_frames': [1,31], 'run_frames': [1,25],
              'attack_frames': [1,25], 'attack_phases': {'anticipation': [0,.28], 'slash': [.28,.56], 'recovery': [.56,1]},
              'game_attack_seconds': .48, 'game_contact_seconds': .216},
    'animals': {'walk_frames': [1,37], 'run_frames': [1,25], 'attack_frames': [1,31],
                'Hare': 'paired hind-leg hopping, short tail', 'WildBoar': 'short stride, low lift',
                'Tiger': 'long stance walk, gallop run', 'Wolf': 'four beat walk, diagonal trot run',
                'VillageDog': 'four beat walk, diagonal trot run', 'Stag': 'four beat walk, paired gallop',
                'Doe': 'four beat walk, paired gallop'},
    'sprite_sampling': {'walk': 12, 'run': 8, 'attack': 8, 'idle': 1, 'loop_duplicate_endpoint': False},
    'notes': 'Fixed root pivot and projection across all frames. Runtime sprite sampling, no skeletal blending. Game build/run not verified.'
}
(b.ROOT/'Metadata/animation_blending.json').write_text(json.dumps(metadata,indent=2),encoding='utf-8')
print('ANIMATION_AUTHORING_COMPLETE',flush=True)
