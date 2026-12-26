"""Run Blender -b --factory-startup -P assets/blender/props/build.py"""
import bpy, sys, random, struct, json
from pathlib import Path
from math import *
from mathutils import Vector as V, Quaternion as Q
from mathutils.bvhtree import BVHTree
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from validate import models, check
out=here.parents[1]/'runtime'
X,Y,Z=V((1,0,0)),V((0,1,0)),V((0,0,1))
# linear pigment, roughness, metal, glow, livery
gold=(.76,.39,.095,.34,.79,0,0)
trim=(.97,.67,.26,.28,.68,0,0)
dark=(.039,.046,.066,.5,.58,0,0)
stone=(.38,.35,.31,.82,.04,0,0)
bone=(.76,.66,.49,.58,.1,0,0)
slate=(.115,.14,.19,.78,.12,0,0)
team=(.69,.71,.75,.36,.43,0,.98)
light=(.78,.86,1,.24,.12,.61,1)
eye=(1,.76,.28,.28,.1,.86,0)
coal=(.068,.049,.068,.84,.04,0,0)
fire=(1,.085,.006,.48,0,.69,0)
green=(.034,1,.38,.29,.1,.55,0)
jade=(.017,.37,.19,.33,.35,0,0)
red=(.84,.115,.028,.46,.43,0,0)

def joint(name='root',p=(0,0,0),parent='root',side=0):
    global active
    if name not in bones: bones[name]=(V(p),parent,side)
    active=list(bones).index(name)

def loft(p,r,m,profile,n=8,rot=None):
    # Horizontal polygon rings from bottom to top. Slightly rounded normals retain the bevel.
    rot=rot or Q()
    start=len(pts)
    shade=rng.uniform(.9,1.06)
    for j,(h,s) in enumerate(profile):
        for i in range(n):
            a=tau*(i+.5)/n
            x,z=cos(a)/cos(pi/n),sin(a)/cos(pi/n)
            k=len(pts)
            pts.append(V(p)+rot@V((r[0]*s*x,r[1]*h,r[2]*s*z)))
            wear=1.17 if j==len(profile)-2 and len(profile)>3 else 1
            paint.append((active,m,shade*wear*rng.uniform(.95,1.05)*(.91+.11*h)))
            if j:
                b=k+1 if i<n-1 else k-n+1
                faces.extend([(k-n,k,b),(k-n,b,b-n)])
    t=len(pts)-n
    for i in range(1,n-1):
        faces.extend([(start,start+i,start+i+1),(t,t+i+1,t+i)])

def block(p,r,m,n=8,rot=None,b=.16,t=1):
    loft(p,r,m,[(-1,1-b),(-1+b,1),(1-b,t),(1,t*(1-b))],n,rot)
def gem(p,r,m,n=6,rot=None):
    loft(p,r,m,[(-1,.04),(.18,1),(1,.035)],n,rot)
def rod(a,b,r,m,n=6,t=1):
    d=V(b)-V(a)
    block((V(a)+V(b))*.5,(r,d.length/2,r),m,n,Y.rotation_difference(d),.14,t)
def disk(p,r,h,m,n=12):
    block(p,(r,h,r),m,n,Q(Z,-pi/2))
def circ(a):
    return V((cos(a),0,sin(a)))
def ring(p,r,w,m,n=20,arc=tau,start=0):
    for i in range(n):
        a=start+arc*(i+.5)/n
        block(V(p)+Q(X,a)@Y*r,(w,w,r*tan(arc/n/2)*1.02),m,4,Q(X,a),.12)
def rune(p,r,m=light):
    for s in [-1,1]:
        for t in [-1,1]:
            rod(V(p)+Y*r*s,V(p)+Z*r*.62*t,.109*r,m,4)
    gem(p,(r*.22,r*.51,r*.22),m,4)
def barrel(a,b,r,m):
    d=V(b)-V(a)
    for u,v,f,c in [(0,.92,.86,m),(.08,.24,1,gold),(.73,.96,1.04,gold),(.94,1,.81,dark),(.99,1.005,.48,fire)]:
        rod(V(a)+u*d,V(a)+v*d,r*f,c,12)

def minion(kind):
    siege=kind=='siege'
    flying=kind=='ranged'
    if siege:
        block((-.1,.75,0),(.74,.39,.51),dark,10)
        for s in [-1,1]:
            for i in range(3):
                x=.45-i*.5
                block((x,.91,.31*s),(.31,.29,.29),team,8,Q(Z,.22),.32,.7)
                rod((x,.91,s*.61),(x-.12,1.09,s*.58),.039,trim,4)
                joint(f'leg{s}{i}',(x,.67,.35*s),side=s*(-1)**i)
                k=(x+.05,.59,.79*s)
                rod((x,.7,.34*s),k,.116,dark)
                rod(k,(x+.14,.0123,.88*s),.152,stone,6,.39)
                block(k,(.17,.15,.15),gold,6)
                joint()
            rod((.56,.51,s*.24),(1.03,.66,s*.33),.092,gold,6,.16)
        block((.61,.68,0),(.29,.24,.34),stone)
        disk((.89,.7,0),.17,.04,dark)
        disk((.94,.7,0),.104,.02,eye)
        for s in [-1,1]:
            rod((-.65,.74,.24*s),(-.95,.93,.24*s),.085,dark,8)
            rod((-.89,.89,.24*s),(-.98,.95,.24*s),.093,gold,8)
        rune((-.863,.767,0),.139)
        joint('gun',(-.38,1,0))
        barrel((-.46,.99,0),(.44,1.61,0),.35,slate)
        for s in [-1,1]:
            disk((.31,.85,.0+s*.21),.05,.05,gold,6)
        joint('muzzle',(.44,1.61,0),'gun')
        return
    if flying:
        gem((0,.54,0),(.215,.424,.215),light,8)
        gem((0,.095,0),(.056,.095,.056),trim)
        for y,r,h,c in [(.29,.18,.071,gold),(.79,.29,.07,dark),(.85,.34,.036,trim),(.98,.307,.12,team),(1.1,.135,.04,gold)]:
            block((0,y,0),(r,h,r),c,8,t=.46 if y==.98 else 1)
        for i in range(4):
            v=circ(pi/4+i*pi/2)
            rod(v*.18+Y*.28,v*.32+Y*.82,.032,gold,4)
        ring((-.11,.92,0),.302,.028,gold,14,pi,-pi/2)
        for s in [-1,1]:
            joint('arm'+str(s),(0,.75,.38*s),side=s)
            gem((.02,.63,s*.415),(.116,.28,.114),team,6,Q(X,-s*.24))
            block((.05,.704,.404*s),(.14,.049,.15),gold)
            gem((.1,.295,.45*s),(.047,.093,.047),light)
        joint()
        rune((-.246,.564,0),.156,gold)
        disk((.285,.78,0),.1,.032,gold)
        disk((.323,.78,0),.065,.019,eye)
        joint('muzzle',(.35,.78,0))
        return
    block((0,.56,0),(.244,.23,.221),slate,t=1.24)
    block((0,.436,0),(.257,.052,.25),gold)
    block((0,.94,0),(.245,.19,.25),stone,8,b=.32)
    block((.169,.942,0),(.102,.086,.213),dark,6)
    block((.27,.955,0),(.018,.022,.13),eye,4)
    block((0,1.072,0),(.26,.064,.272),gold)
    block((-.046,1.16,0),(.195,.09,.056),team,6,Q(Z,-.26),.22,.63)
    for s in [-1,1]:
        for i in range(3):
            disk((.468,.56+.213*cos(i*1.12+.36),.41+s*.213*sin(i*1.12+.36)),.021,.014,trim,6)
    block((-.252,.621,0),(.032,.157,.173),team,4)
    rune((-.293,.625,0),.119,trim)
    rune((.296,.64,0),.104)
    for s in [-1,1]:
        joint('leg'+str(s),(0,.41,.152*s),side=s)
        rod((0,.41,.152*s),(0,.1,.164*s),.11,dark)
        block((.044,.113,.164*s),(.187,.113,.14),stone,6,t=.8)
        joint('arm'+str(s),(0,.718,.342*s),side=s)
        rod((0,.71,.34*s),(.236,.475,.396*s),.095,dark)
        block((0,.72,.338*s),(.185,.137,.16),team)
        block((.226,.475,.396*s),(.107,.108,.107),gold,6)
    disk((.349,.56,.41),.344,.061,gold,8)
    disk((.401,.56,.41),.284,.04,team,8)
    rune((.452,.56,.41),.207,trim)
    joint('arm-1')
    rod((.17,.294,-.4),(.4,.921,-.4),.04,gold)
    for i in range(3):
        block((.39,.89,-.4),(.18,.157,.038),slate,4,Q(Z,-.34)@Q(Y,i*pi/3),.28)
    gem((.45,1.045,-.4),(.069,.094,.069),eye)
    joint('muzzle',(.45,1.045,-.4),'arm-1')

def turret():
    for i in range(3):
        v=circ(tau*i/3+pi)
        rod(Y*.5,v*.415+Y*.082,.053,dark)
        block(v*.415+Y*.065,(.1,.065,.088),gold,6)
        block(v*.21+Y*.3,(.081,.078,.082),red,6)
    block((0,.47,0),(.225,.083,.225),gold)
    joint('gun',(0,.57,0))
    block((-.06,.708,0),(.246,.194,.22),red,6)
    for s in [-1,1]:
        barrel((-.34,.806,.24*s),(.422,.806,.24*s),.14,team)
    for i in range(3):
        block((-.308,.653+i*.063,0),(.017,.017,.104),dark,4)
    for s in [-1,1]:
        for i in range(3):
            rod((.092+i*.049,.806,.24*s),(.122+i*.049,.806,.24*s),.128,trim,12)
    disk((.22,.685,0),.119,.06,dark)
    disk((.288,.685,0),.076,.016,eye)
    rod((-.21,.8,0),(-.33,1.149,0),.014,gold)
    gem((-.33,1.15,0),(.048,.05,.048),light)
    joint('muzzle',(.422,.806,.24),'gun')

def relic():
    ring((0,.538,0),.302,.031,gold,24)
    gem((0,.51,0),(.135,.316,.154),jade,8)
    for s in [-1,1]:
        block((s*.14,.53,0),(.041,.176,.06),green,4)
        block((s*.14,.53,0),(.042,.061,.173),green,4)
        for i in range(3):
            gem((0,.54+i*.098,s*(.35+i*.028)),(.05,.149,.052),gold if i!=1 else green,6,Q(X,s*.65))
    for y in [.11,.89]:
        gem((0,y,0),(.081,.11,.081),trim)
        block((0,y,0),(.086,.023,.086),jade)
def tower(inner):
    w=1.22 if inner else 1
    for y,h,r,t,c in [
        (.22,.22,1.63,.93,slate),(.51,.093,1.52,.98,gold),(.82,.25,1.42,.94,stone),
        (1.15,.12,1.34,.9,dark),(2.52,1.33,1.15,.65,slate),(3.96,.15,.91,1.19,gold),
        (4.36,.26,1.09,1.24,stone),(4.69,.09,1.36,1,dark),(4.83,.071,1.36,1,gold),
        (5.02,.14,1.06,.68,slate),(5.18,.037,.68,1,light)]:
        block((0,y,0),(r*w,h,r*w),c,12,t=t)
    if inner:
        for s in [-1,1]:
            rod((0,4.5,1.37*s),(0,6.93,2.05*s),.241,slate,6,.63)
            gem((0,6.95,2.05*s),(.213,.759,.213),gold,5)
            gem((0,7.21,2.05*s),(.109,.705,.109),light,5)
    for i in range(8 if inner else 6):
        a=tau*i/(8 if inner else 6)
        v=circ(a)*w
        q=Q(Y,-a)
        for y,h,r,d,c in [(1.1,.77,1.34,.28,stone),(1.83,.098,1.29,.29,gold),(2.87,1.01,1.06,.155,gold),(4.28,.47,1.12,.245,dark)]:
            block(v*r+Y*y,(d,h,d*1.18),c,4,q@Q(Z,.201),.15,.74)
        if i%2==0:
            gem(v*1.28+Y*2.57,(.09,.42,.105),light,4,q@Q(Z,.201))
            rod(v*1.14+Y*4.58,v*1.63+Y*5.82,.213,gold,6,.71)
            rod(v*1.63+Y*5.75,v*.836+Y*6.85,.164,trim,6,.062)
            gem(v*1.66+Y*5.76,(.154,.282,.154),team)
        else:
            block(v*1.404+Y*3.39,(.041,.98,.383),team,4,q,.024)
            gem(v*1.404+Y*2.49,(.044,.46,.349),team,4,q)
            for y in [2.58,4.32]:
                block(v*1.404+Y*y,(.06,.047,.405),trim,4,q)
            gem(v*1.46+Y*3.52,(.034,.45,.19),trim,4,q)
    gem((0,6.61,0),(.8*w,1.39,.8*w),light,6)
    for i in range(6):
        gem(circ(i*pi/3)*.76*w+Y*6.34,(.157,.704,.157),team,5,Q(Y,-i*pi/3)@Q(Z,-.22))
    if inner:
        for i in range(8):
            v=circ(i*pi/4)
            block(v*1.74+Y*1.09,(.41,1.03,.368),slate,4,Q(Y,-i*pi/4)@Q(Z,.24),.17,.54)
            gem(v*1.59+Y*2.25,(.209,.594,.209),light)

def gate():
    p=Y*5
    for x,r,w,m in [(0,4.01,.46,stone),(.39,4.21,.149,gold),(.42,3.66,.17,dark),(.49,3.49,.08,light),(-.42,3.67,.14,gold)]:
        ring(p+X*x,r,w,m,32)
    disk(p,3.51,.067,(.16,.32,.49,.29,.23,.21,1),40)
    for i in (1,3,4):
        ring(p-X*.14,i*.717,.055,gold if i==3 else light,24)
    rune((-.32,5,0),1.83,light)
    for i in range(1,5):
        ring(p+X*.106,i*.717,.026 if i<4 else .081,light,24)
    rune((.25,5,0),2,light)
    for i in range(16):
        q=Q(X,i*pi/8)
        block(p+q@Y*4.06+X*.5,(.26,.47,.248),slate,4,q)
        gem(p+q@Y*4.06+X*.8,(.106,.314,.159),light,4,q)
    for y,h,w,m in [(.235,.235,4.49,slate),(.531,.082,4.37,gold),(.79,.2,4.22,stone),(1.064,.086,4.14,dark)]:
        block((0,y,0),(1.49,h,w),m,4,b=.07)
    for s in [-1,1]:
        z=s*3.52
        for y,h,r,c,t in [(1.59,.48,.883,slate,.84),(2.05,.092,.79,gold,1),(3.26,1.17,.73,stone,.54),(4.81,.6,.46,bone,1.53),(5.45,.109,.76,gold,1),(5.91,.43,.416,slate,.83),(6.35,.078,.441,gold,1)]:
            block((.92,y,z),(r,h,r),c,6,t=t)
        gem((.93,6.63,z),(.38,.54,.36),stone)
        block((1.348,5.95,z),(.058,.054,.27),light,4)
        for d in [-1,1]:
            rod((1,5.163,z+.59*d),(1.72,4.49,z+.11*d),.239,stone)
            block((1,5.27,z+.624*d),(.46,.32,.315),slate,6)
        rod((1.81,4.92,z),(1.81,1.32,z),.138,gold,4,.12)
        rod((1.81,4.14,z-.57),(1.81,4.14,z+.57),.082,trim)
        gem((1.81,3.14,z),(.089,1.01,.22),team,4)
        gem((0,9.17,s*.86),(.32,1.24,.28),gold,6,Q(X,s*.451))
    gem((0,9.55,0),(.651,1.45,.74),gold)
    gem((.54,9.63,0),(.31,1.05,.5),light)

def titan():
    block((0,4.21,0),(1.48,1.98,1.59),coal,9,Q(Z,-.13),.31,1.36)
    gem((1.49,4.56,0),(.561,1.55,1.21),fire,7)
    gem((2,4.81,0),(.21,.81,.48),eye)
    for s in [-1,1]:
        joint()
        for i in range(4):
            rod((.681,3.53+i*.586,s*1.28),(1.89,3.05+i*.667,s*(.18+i*.153)),.373,slate,5,.43)
        for i in range(6):
            gem((-1.72+i*.52,5.78,s*1.51),(.63,rng.uniform(1.14,2.4),.621),coal if i%2 else slate,5,Q(X,s*.353)@Q(Z,.65))
        joint('leg'+str(s),(0,2.96,s*.91),side=s)
        rod((0,3.14,s*.91),(.41,1.55,s*1.15),.77,coal)
        rod((.41,1.74,s*1.15),(-.1,.33,s*1.29),.513,fire)
        block((.12,1.05,s*1.21),(.77,.69,.76),slate,7,b=.31,t=.78)
        block((.35,.394,s*1.29),(.96,.394,.78),coal)
        for j in range(3):
            block((1.08,.281,s*1.29+(j-1)*.451),(.48,.281,.21),slate,5)
        joint('arm'+str(s),(.14,5.66,s*2.18),side=s)
        k=1 if s==1 else .675
        rod((.1,5.65,s*2.16),(.16,3.83,s*3.09),.94,coal,7,.702)
        block((0,5.62,s*2.48),(1.31,1.067,1.171),slate,7,Q(X,s*.31),.331)
        gem((1.24,5.65,s*2.57),(.164,.57,.349),team,5)
        for j in range(4):
            gem((-.68+j*.46,6.29,s*2.69),(.444,rng.uniform(.8,1.47),.441),coal,5,Q(X,s*.61)@Q(Z,.392))
        rod((.16,4.12,s*3.09),(1.27,2.09,s*3.18),.843*k,fire)
        for j in range(3):
            block((.27+j*.382,3.91-j*.667,s*3.17),(.964*k,.38,.941*k),slate if j!=1 else coal,7,Q(Z,.524),.194)
        block((1.41,1.942,s*3.23),(1.16*k,.984*k,1.16*k),coal,7,b=.31)
        for j in range(4):
            block((1.97,1.82,s*3.23+(j-1.5)*.531*k),(.716*k,.748*k,.248*k),slate,5,Q(Z,.21),.223)
        block((1.88,2.21,s*(3.23-k)),(.66*k,.343*k,.42*k),coal,6,Q(Z,-.4))
    joint()
    # Layered basalt scutes shield the exposed spine below the sanctuary.
    for i in range(5):
        for s in [-1,1]:
            block((-1.18-.13*i,3.04+.618*i,s*(.54+.062*i)),(.49,.471,.792),slate if i%2 else coal,5,Q(X,s*.38)@Q(Z,.39),.23,.84)
        gem((-1.69-.114*i,3.15+i*.59,0),(.141,.338,.147),fire,5)
    block((1.56,5.98,0),(.88,.75,.92),coal,7,b=.3)
    block((2.139,5.55,0),(.43,.293,.682),slate,6)
    for s in [-1,1]:
        block((2.501,6.041,s*.367),(.113,.104,.29),eye,4,Q(X,s*.335))
        block((2.265,6.391,s*.418),(.28,.176,.554),slate,5,Q(X,s*.335))
        rod((1.43,6.11,s*.61),(1.01,7.39,s*1.32),.301,stone,6,.055)
        for i in range(3):
            gem((2.54,5.78,s*(.141+i*.16)),(.082,.176,.061),bone,4)
    for j in range(3):
        block((-.951,6.05+j*.21,0),(1.68-j*.116,.142,1.54-j*.12),stone,4)
    for s in [-1,1]:
        for j in range(3):
            x=-2+j
            h=.941 if j!=2 else (.651 if s<0 else .37)
            rod((x,6.53,s),(x,6.53+2*h,s),.211,stone,8,.79)
            block((x,6.64,s),(.291,.123,.291),gold,4)
            block((x,6.51+2*h,s),(.273,.12,.273),bone,4)
        block((-1.55,8.71,s),(1.051,.139,.36),stone,4)
    gem((-1.23,7.39,0),(.59,1.61,.591),fire)
    joint('muzzle',(2.61,1.82,3.23),'arm1')

def export(name):
    normals=[V((0,0,0)) for p in pts]
    for a,b,c in faces:
        f=(pts[b]-pts[a]).cross(pts[c]-pts[a]).normalized()
        for i in (a,b,c): normals[i]+=f
    tree=BVHTree.FromPolygons(pts,faces,all_triangles=True)
    height=max(p.y for p in pts)
    colors=[]; uv=[]; masks=[]; ids=[]
    for p,n,(j,m,k) in zip(pts,normals,paint):
        n.normalize()
        q=Z.rotation_difference(n)
        ao=1
        for i in range(12):
            z=(i+.5)/12
            d=q@V((sqrt(1-z*z)*cos(2.4*i),sqrt(1-z*z)*sin(2.4*i),z))
            dist=tree.ray_cast(p+n*.0009,d,height*.19)[3]
            if dist!=None: ao-=.061*(1-dist/(height*.19))
        k*= (.78+.27*p.y/height)*(.76+.24*ao)
        colors.append([min(1,x*k) for x in m[:3]]+[ao])
        uv.append(m[3:5]); masks.append(m[5:]); ids.append((j,0,0,0))
    buf=bytearray()
    doc=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(name=name,mesh=0)],accessors=[],bufferViews=[])
    def acc(rows,fmt='f',bounds=False):
        while len(buf)%4: buf.append(0)
        off=len(buf); l=len(rows[0])
        pack=struct.Struct('<'+str(l)+fmt).pack
        for row in rows: buf.extend(pack(*row))
        i=len(doc['accessors'])
        doc['bufferViews'].append(dict(buffer=0,byteOffset=off,byteLength=len(buf)-off))
        a=dict(bufferView=i,componentType=5126 if fmt=='f' else 5123,count=len(rows),type={1:'SCALAR',2:'VEC2',3:'VEC3',4:'VEC4',16:'MAT4'}[l])
        if bounds: a.update(min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows))))
        doc['accessors'].append(a)
        return i
    attrs=dict(POSITION=acc(pts,bounds=True),NORMAL=acc(normals),COLOR_0=acc(colors),TEXCOORD_0=acc(uv),TEXCOORD_1=acc(masks))
    doc['meshes']=[dict(primitives=[dict(attributes=attrs,indices=acc([(i,) for f in faces for i in f],'H'))])]
    if len(bones)>1:
        attrs.update(JOINTS_0=acc(ids,'H'),WEIGHTS_0=acc([(1,0,0,0)]*len(ids)))
        inv=[]
        doc['nodes'][0]['skin']=0
        doc['scenes'][0]['nodes'].append(1)
        for key,(p,parent,s) in bones.items():
            inv.append([1,0,0,0,0,1,0,0,0,0,1,0,*(-p),1])
            doc['nodes'].append(dict(name=key,translation=list(p-bones[parent][0])))
            if key!='root': doc['nodes'][1+list(bones).index(parent)].setdefault('children',[]).append(len(doc['nodes'])-1)
        doc['skins']=[dict(joints=list(range(1,len(bones)+1)),inverseBindMatrices=acc(inv),skeleton=1)]
        doc['animations']=[]
        for clip in models[name][1]:
            anim=dict(name=clip,channels=[],samplers=[])
            doc['animations'].append(anim)
            duration=dict(idle=2,run=.74 if name=='titan' else .36,hit=.28,stun=.86,death=1.14,jump=2.2,cast_1=1.4).get(clip,.59)
            times=acc([(duration*i/12,) for i in range(13)],bounds=True)
            for idx,(key,(p,parent,s)) in enumerate(bones.items(),1):
                if key=='muzzle': continue
                poses=[pose(name,clip,key,s,i/12,height) for i in range(13)]
                for path,rows in zip(['translation','rotation'],zip(*poses)):
                    if all(v==rows[0] for v in rows): continue
                    anim['channels'].append(dict(sampler=len(anim['samplers']),target=dict(node=idx,path=path)))
                    anim['samplers'].append(dict(input=times,output=acc(rows),interpolation='LINEAR'))
    doc['buffers']=[dict(byteLength=len(buf))]
    js=json.dumps(doc,separators=(',',':')).encode()
    js+=b' '*(-len(js)%4); buf.extend(bytes(-len(buf)%4))
    path=out/(name+'.glb')
    path.write_bytes(struct.pack('<4s4I',b'glTF',2,28+len(js)+len(buf),len(js),0x4e4f534a)+js+struct.pack('<II',len(buf),0x004e4942)+buf)
    check(path)

def pose(name,clip,key,s,t,h):
    p,parent,_=bones[key]
    v=p-bones[parent][0]; a=y=0
    root=key=='root'; arm=key.startswith('arm'); leg=key.startswith('leg')
    wave=sin(t*tau); pulse=sin(pi*t)**2
    big=name=='titan'
    if clip=='idle':
        if root: v.y+=h*(.044 if name=='minion_ranged' else .011)*pulse
        if arm: a=.093*wave
        if key=='gun': y=.32*wave
    if clip=='run':
        if root: v.y+=h*.037*wave**2
        if leg: a=s*.52*wave
        if arm: a=-s*.35*wave
    if clip.startswith('basic'):
        strike=exp(-((t-.578)/.135)**2)
        draw=exp(-((t-.281)/.15)**2)
        side=1 if clip=='basic_b' else -1
        if root: y=side*(.28*draw-.39*strike)
        if arm and (s==side or name=='minion_ranged'):
            a=1.12*strike-.55*draw if big or name=='minion_ranged' else (1.49*draw-.64*strike if s<0 else .57*strike)
        if key=='gun': v.x-=.146*strike; a=.24*strike
    if clip=='hit' and root: a=.14*pulse; v.x-=.089*h*pulse
    if clip=='stun' and root: y=.256*wave; a=-.07*pulse
    if clip=='death' and root: a=1.52*t*t; v.y=h*(.093*pulse-.29*t*t)
    if clip=='cast_1':
        up=min(1,t*2.5)*max(0,min(1,(.66666-t)*5))
        down=max(0,min(1,(t-.50)*6,(1-t)*4))
        lean=.09*up-.46*down
        offset=Y*(-.28*down)
        # Keep the feet fixed as the torso pitches forward.
        if leg:
            a=-lean
            v=Q(Z,-lean)@(p-offset)
        if arm:
            a=2.36*up+.53*down
            v.y-=(.073 if s==1 else .452)*down
        if root: a=lean; v=offset
    if clip=='jump':
        if root: v.y=-7*(1-t)**2+.26*sin(pi*t); a=-.21*pulse
        if arm: a=(1-t)*(1.61+s*.42*wave)
        if leg: a=.47*s*pulse
    q=Q(Y,y)@Q(Z,a)
    return tuple(v),(q.x,q.y,q.z,q.w)

assert bpy.app.version[:2]==(5,3)
for name in models:
    rng=random.Random(name)
    pts=[]; faces=[]; paint=[]; bones={}
    joint()
    if name.startswith('minion'): minion(name.split('_')[1])
    elif name.startswith('tower'): tower(name.endswith('inner'))
    else: globals()[name]()
    export(name)
