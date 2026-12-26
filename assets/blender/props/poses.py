"""Evaluate exported single-influence joint tracks in Blender for review."""
from mathutils import Matrix,Quaternion,Vector

def sample(d,get,data,clip,key):
    anim=next(a for a in d['animations'] if a['name']==clip)
    tracks={}
    for channel in anim['channels']:
        target=channel['target']
        tracks[target['node'],target['path']]=get(anim['samplers'][channel['sampler']]['output'])[key]
    skin=d['skins'][0]
    world={}; bind=[]
    for i,inv in zip(skin['joints'],get(skin['inverseBindMatrices'])):
        node=d['nodes'][i]
        offset=tracks.get((i,'translation'),node['translation'])
        x,y,z,w=tracks.get((i,'rotation'),(0,0,0,1))
        transform=world.get(i,Matrix.Identity(4))@Matrix.Translation(offset)@Quaternion((w,x,y,z)).to_matrix().to_4x4()
        for child in node.get('children',[]): world[child]=transform
        bind.append(transform@Matrix.Translation(inv[12:15]))
    matrices=[bind[j[0]] for j in data['JOINTS_0']]
    return [m@Vector(p) for m,p in zip(matrices,data['POSITION'])],[m.to_3x3()@Vector(n) for m,n in zip(matrices,data['NORMAL'])]
