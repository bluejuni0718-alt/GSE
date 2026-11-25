"""Pack Blender-baked animation sheets into validated runtime pages (stdlib only)."""
from pathlib import Path
import hashlib, json
ROOT=Path(__file__).resolve().parents[2]
SOURCE=ROOT/'Resource/Sangeuneul_Animation_v02'
SHEETS=SOURCE/'Sprites'
OUT=ROOT/'SimpleGame/Assets/Animations'
SHEETS.mkdir(parents=True,exist_ok=True)
OUT.mkdir(parents=True,exist_ok=True)
files=sorted((SOURCE/'Characters').glob('*.glb'))+sorted((SOURCE/'Animals').glob('*.glb'))
assert len(files)==34,'Expected 27 humans and 7 animals'
stride=3072*384*4
sheets=[]
for model in files:
    path=SHEETS/(model.stem+'.rgba')
    # One-time migration from the first bake output; all targets remain in this workspace.
    if not path.exists():
        old=OUT/path.name
        assert old.resolve().is_relative_to(ROOT.resolve()) and path.resolve().is_relative_to(ROOT.resolve())
        old.replace(path)
        preview=OUT/(model.stem+'.png')
        if preview.exists():preview.replace(SHEETS/preview.name)
    data=path.read_bytes()
    assert len(data)==stride,(path,len(data))
    sheets.append(data)
# Complete all validation before publishing the manifest. Publish the manifest last.
for page in range((len(sheets)+7)//8):
    target=OUT/('page'+str(page)+'.rgba')
    temporary=target.with_suffix('.tmp')
    temporary.write_bytes(b''.join(sheets[page*8:page*8+8]))
    temporary.replace(target)
manifest=OUT/'animations.txt'
temporary=OUT/'animations.tmp'
temporary.write_text('2 '+str(len(files))+'\n'+'\n'.join(p.stem for p in files)+'\n',encoding='ascii')
temporary.replace(manifest)
metadata={
    'schema':2,'cell_pixels':96,'columns':32,'directions':['front','back','left','right'],
    'models_per_page':8,'foot_uv':[.5,.9],
    'clips':{'idle':[0,1],'walk':[1,12],'attack':[13,8],'run':[21,8]},
    'loop_endpoint_included':False,'attack_endpoint_included':True,
    'models':[p.stem for p in files],'rgba_bytes':sum(map(len,sheets)),
    'source_sha256':{p.stem:hashlib.sha256(p.read_bytes()).hexdigest() for p in files},
    'validation':'Blender: each rendered cell nonempty and padded; fixed projection across all clips and directions',
    'game_build_and_execution':'not performed'
}
(SOURCE/'Metadata/animation_runtime.json').write_text(json.dumps(metadata,indent=2),encoding='utf-8')
print('ANIMATION_PACK_COMPLETE',len(files),len(sheets)*stride,'bytes')
