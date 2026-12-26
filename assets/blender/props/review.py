"""Headless Cycles contact sheets from the shipped binary attributes."""
import bpy,sys
from math import *
from mathutils import Vector as V,Quaternion as Q
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from validate import read,models
from poses import sample
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
sc.render.engine='CYCLES'
sc.cycles.samples=20
sc.cycles.max_bounces=1
sc.cycles.use_denoising=True
sc.render.resolution_x=1320
sc.render.resolution_y=1080
sc.render.resolution_percentage=100
sc.world=bpy.data.worlds.new('Dusk')
sc.world.color=(.042,.057,.091)
bpy.ops.object.camera_add(location=(0,0,12))
sc.camera=bpy.context.object
sc.camera.data.type='ORTHO'
sc.camera.data.ortho_scale=11
for loc,color,e in [((-4,7,4),(1,.8,.58),6),((3,2,-4),(.35,.69,1),8),((3,1,4),(.58,.71,1),2)]:
    bpy.ops.object.light_add(type='SUN',location=loc)
    ob=bpy.context.object
    ob.rotation_euler=V(loc).to_track_quat('Z','Y').to_euler()
    ob.data.color=color; ob.data.energy=e; ob.data.angle=.18
mat=bpy.data.materials.new('Paint')
mat.use_nodes=True
tree=mat.node_tree
bs=tree.nodes.get('Principled BSDF')
for key in ['Base Color','Emission Color','Metallic','Roughness']:
    node=tree.nodes.new('ShaderNodeAttribute')
    node.attribute_name=key
    tree.links.new(node.outputs['Color' if 'Color' in key else 'Fac'],bs.inputs[key])
bs.inputs['Emission Strength'].default_value=8
dest=Path('/tmp/sundergate-props')
dest.mkdir(exist_ok=True)
for sheet,names in enumerate([list(models)[:3],['tower_outer','tower_inner','gate'],['titan','turret','relic'],['titan']*3]):
    for ob in list(sc.objects):
        if ob.type=='MESH': bpy.data.objects.remove(ob,do_unlink=True)
    for row,name in enumerate(names):
        d,get=read(here.parents[1]/'runtime'/(name+'.glb'))
        pr=d['meshes'][0]['primitives'][0]
        data={k:get(i) for k,i in pr['attributes'].items()}
        ids=[i[0] for i in get(pr['indices'])]
        for col,angle in enumerate([0,-52,139,-28]):
            tint=(.045,.51,1) if col%2==0 else (1,.107,.027)
            rot=Q((1,0,0),.26 if col!=3 else .43)@Q((0,1,0),radians(angle-90))
            pos,norm=data['POSITION'],data['NORMAL']
            if sheet==3:
                clip=['cast_1','jump','basic_b'][row]
                key=[[0,5,8,9],[0,3,6,12],[0,3,7,12]][row][col]
                pos,norm=sample(d,get,data,clip,key)
                rot=Q((1,0,0),.1)@Q((0,1,0),-1.04)
                print(clip,key,{d['nodes'][i+1]['name']:round(min(p.y for p,j in zip(pos,data['JOINTS_0']) if j[0]==i),3) for i in range(5)},flush=True)
            points=[rot@V(v) for v in pos]
            lo=V(list(map(min,zip(*points)))); hi=V(list(map(max,zip(*points))))
            scale=2.61/max(hi.x-lo.x,hi.y-lo.y) if col<3 else min(.54,.99/(hi.y-lo.y))
            center=V(([-3.97,-.97,2.03,4.48][col],3-row*3,0))
            mesh=bpy.data.meshes.new(name)
            mesh.from_pydata([(v-(hi+lo)/2)*scale+center for v in points],[],list(zip(*[iter(ids)]*3)))
            mesh.update()
            obj=bpy.data.objects.new(name,mesh)
            sc.collection.objects.link(obj)
            mesh.materials.append(mat)
            for f in mesh.polygons: f.use_smooth=True
            mesh.normals_split_custom_set_from_vertices([rot@V(v) for v in norm])
            for key in ['Base Color','Emission Color','Metallic','Roughness']:
                att=mesh.color_attributes.new(name=key,type='FLOAT_COLOR',domain='POINT')
                for a,c,(r,m),(g,t) in zip(att.data,data['COLOR_0'],data['TEXCOORD_0'],data['TEXCOORD_1']):
                    rgb=[x*(1-t+t*z) for x,z in zip(c,tint)]
                    a.color=tuple([x*c[3] for x in rgb] if key=='Base Color' else [x*g for x in rgb] if key=='Emission Color' else [m if key=='Metallic' else r]*3)+ (1,)
    sc.render.filepath=str(dest/f'{sheet}.png')
    bpy.ops.render.render(write_still=True)
