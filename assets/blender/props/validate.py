"""Standalone binary checks. No Blender dependency."""
import struct,json,math
from pathlib import Path
clips='idle run basic_a basic_b hit stun death'.split()
models={'minion_melee':(1.25,clips),'minion_ranged':(1.25,clips),'minion_siege':(1.9,clips),'turret':(1.2,['idle','basic_a']),'relic':(1,[]),'tower_outer':(8,[]),'tower_inner':(8,[]),'gate':(11,[]),'titan':(9,clips+['cast_1','jump'])}

def read(path):
    b=path.read_bytes()
    magic,version,size,n,k=struct.unpack_from('<4s4I',b)
    assert (magic,version,size,k)==(b'glTF',2,len(b),0x4e4f534a)
    doc=json.loads(b[20:20+n])
    assert struct.unpack_from('<II',b,20+n)==(len(b)-28-n,0x004e4942)
    data=b[28+n:]
    def rows(i):
        a=doc['accessors'][i]; view=doc['bufferViews'][a['bufferView']]
        fmt={5126:'f',5123:'H'}[a['componentType']]
        width=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)[a['type']]
        o=view['byteOffset']
        r=list(struct.iter_unpack('<'+str(width)+fmt,data[o:o+view['byteLength']]))
        assert o%4==0 and len(r)==a['count'] and all(math.isfinite(v) for row in r for v in row)
        return r
    return doc,rows

def check(path):
    d,get=read(path)
    name=path.stem; h,required=models[name]
    prim=d['meshes'][0]['primitives'][0]
    attrs=prim['attributes']
    expected=dict(POSITION=3,NORMAL=3,COLOR_0=4,TEXCOORD_0=2,TEXCOORD_1=2)
    if required: expected.update(JOINTS_0=4,WEIGHTS_0=4)
    assert set(attrs)==set(expected) and 'textures' not in d
    values={k:get(i) for k,i in attrs.items()}
    p=values['POSITION']
    for k,i in attrs.items():
        assert len(values[k])==len(p) and len(values[k][0])==expected[k]
        assert d['accessors'][i]['componentType']==(5123 if k=='JOINTS_0' else 5126)
        if k.startswith(('COLOR','TEX','WEIGHT')): assert all(0<=x<=1 for v in values[k] for x in v)
    assert all(abs(math.hypot(*n)-1)<.001 for n in values['NORMAL'])
    indices=get(prim['indices'])
    assert len(indices)%3==0 and max(indices)[0]<len(p)
    small=name.startswith('minion')
    lo=list(map(min,zip(*p))); hi=list(map(max,zip(*p)))
    print(name,len(indices)//3,path.stat().st_size,round(lo[1],4),round(hi[1],3),flush=True)
    assert len(indices)//3<=(4000 if small else 25000) and path.stat().st_size<=(250000 if small else 900000)
    assert abs(lo[1])<.01 and abs(hi[1]-h)<.06*h and lo[0]<0<hi[0] and lo[2]<0<hi[2]
    for key,actual in [('min',lo),('max',hi)]: assert math.dist(actual,d['accessors'][attrs['POSITION']][key])<1e-5
    if name=='gate': assert abs(hi[2]-lo[2]-9)<.4
    if required:
        skin,=d['skins']; joints=skin['joints']
        assert len(get(skin['inverseBindMatrices']))==len(joints)<=64
        assert all(max(ids)<len(joints) and abs(sum(w)-1)<1e-6 for ids,w in zip(values['JOINTS_0'],values['WEIGHTS_0']))
        # Effect tip must lie forward of the origin in bind pose.
        parents={c:i for i,node in enumerate(d['nodes']) for c in node.get('children',[])}
        i=next(i for i in joints if d['nodes'][i]['name']=='muzzle')
        x=0
        while i is not None:
            x+=d['nodes'][i]['translation'][0]; i=parents.get(i)
        assert x>0
        assert {a['name'] for a in d['animations']}==set(required)
        for a in d['animations']:
            assert a['channels']
            for c in a['channels']:
                s=a['samplers'][c['sampler']]
                times=get(s['input']); poses=get(s['output'])
                assert len(times)==len(poses) and times==sorted(set(times)) and times[0]==(0.,)
                if c['target']['path']=='rotation': assert all(abs(math.hypot(*q)-1)<.001 for q in poses)
    elif name=='gate': assert hi[0]>-lo[0]
    else: assert hi[0]-lo[0]<1.2*(hi[2]-lo[2]) # radial or two-sided
if __name__=='__main__':
    for name in models: check(Path(__file__).resolve().parents[2]/'runtime'/(name+'.glb'))
