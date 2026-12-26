"""Look at built GLBs. blender -b --factory-startup -P render.py -- <mode> <out.png> [args]
  turn <id>              front three-quarter, side, back, game-camera view
  act <id> [clip@t ...]  action poses (defaults to every strike pose), --view=front|back|side|game
  strip <id> <clip> [n]  film strip of a clip
  lineup                 all ten at studio size;  silhouette: black shapes;  small: 150 px game size"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

RT = os.path.normpath(os.path.join(HERE, '../../runtime'))
IDS = 'brakka nyx cinder9 odessa thorne volta grimshaw kitsura pip seraph'.split()
HT = dict(brakka=2.6, nyx=1.8, cinder9=2.4, odessa=1.75, thorne=2.2, volta=1.7, grimshaw=2.3, kitsura=1.75, pip=1.3, seraph=2.0)
TEAM = (.03, .22, 1.0)
sc = bpy.context.scene


def setup(w, h, sil=False):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    sc.render.engine = 'BLENDER_EEVEE'
    sc.eevee.taa_render_samples = 24
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.image_settings.file_format = 'PNG'
    sc.view_settings.view_transform = 'Standard' if sil else 'AgX'
    if not sil:
        sc.view_settings.look = next(i.identifier for i in bpy.types.ColorManagedViewSettings.bl_rna.properties['look'].enum_items) if False else 'AgX - Medium High Contrast'
        sc.view_settings.exposure = .35
    wd = bpy.data.worlds.new('w')
    sc.world = wd
    wd.use_nodes = True
    bg = next(n for n in wd.node_tree.nodes if n.type == 'BACKGROUND')
    bg.inputs[0].default_value = (1, 1, 1, 1) if sil else (.13, .16, .23, 1)
    bg.inputs[1].default_value = 1.0 if sil else .75
    if not sil:
        for az, el, e, col in ((40, 48, 3.6, (1, .87, .68)), (-150, 30, 2.4, (.55, .72, 1)), (-60, 20, .8, (.9, .8, .9))):
            l = bpy.data.lights.new('s', 'SUN')
            l.energy, l.color, l.angle = e, col, .06
            o = bpy.data.objects.new('s', l)
            a, b = math.radians(az), math.radians(el)
            o.rotation_mode = 'QUATERNION'
            o.rotation_quaternion = Vector((math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b))).to_track_quat('Z', 'Y')
            sc.collection.objects.link(o)
        me = bpy.data.meshes.new('g')
        me.from_pydata([(-40, -40, 0), (40, -40, 0), (40, 40, 0), (-40, 40, 0)], [], [(0, 1, 2, 3)])
        m = bpy.data.materials.new('g')
        m.use_nodes = True
        b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        b.inputs['Base Color'].default_value = (.075, .08, .09, 1)
        b.inputs['Roughness'].default_value = .9
        me.materials.append(m)
        next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED').inputs['Specular IOR Level'].default_value = .1
        sc.collection.objects.link(bpy.data.objects.new('g', me))


def material(sil):
    m = bpy.data.materials.new('hero')
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes, nt.links
    if sil:
        N.clear()
        e, o = N.new('ShaderNodeEmission'), N.new('ShaderNodeOutputMaterial')
        e.inputs[0].default_value = (0, 0, 0, 1)
        L.new(e.outputs[0], o.inputs[0])
        return m
    b = next(n for n in N if n.type == 'BSDF_PRINCIPLED')
    c = N.new('ShaderNodeVertexColor')
    c.layer_name = 'COL'
    uv0, uv1 = N.new('ShaderNodeUVMap'), N.new('ShaderNodeUVMap')
    uv0.uv_map, uv1.uv_map = 'UV0', 'UV1'
    s0, s1 = N.new('ShaderNodeSeparateXYZ'), N.new('ShaderNodeSeparateXYZ')
    L.new(uv0.outputs[0], s0.inputs[0])
    L.new(uv1.outputs[0], s1.inputs[0])

    def math_(op, a, v):
        n = N.new('ShaderNodeMath')
        n.operation = op
        if op == 'SUBTRACT':
            n.inputs[0].default_value = v
            L.new(a, n.inputs[1])
        else:
            L.new(a, n.inputs[0])
            n.inputs[1].default_value = v
        return n.outputs[0]
    mix = N.new('ShaderNodeMix')
    mix.data_type = 'RGBA'
    inp = [i for i in mix.inputs if i.type == 'RGBA']
    fac = next(i for i in mix.inputs if i.type == 'VALUE')
    L.new(math_('SUBTRACT', s1.outputs[1], 1.), fac)     # importer flips V
    L.new(c.outputs[0], inp[0])
    inp[1].default_value = (*TEAM, 1)
    colr = next(o for o in mix.outputs if o.type == 'RGBA')
    ao = N.new('ShaderNodeMix')
    ao.data_type, ao.blend_type = 'RGBA', 'MULTIPLY'
    next(i for i in ao.inputs if i.type == 'VALUE').default_value = .55
    ai = [i for i in ao.inputs if i.type == 'RGBA']
    L.new(colr, ai[0])
    L.new(c.outputs[1], ai[1])
    L.new(next(o for o in ao.outputs if o.type == 'RGBA'), b.inputs['Base Color'])
    L.new(s0.outputs[0], b.inputs['Roughness'])
    L.new(math_('SUBTRACT', s0.outputs[1], 1.), b.inputs['Metallic'])
    L.new(c.outputs[0], b.inputs['Emission Color'])
    L.new(math_('MULTIPLY', s1.outputs[0], 8.), b.inputs['Emission Strength'])
    m.use_backface_culling = True       # the game culls, so inside-out parts must show up here
    return m


def load(hid, sil=False, at=(0, 0)):
    before = set(bpy.data.objects)
    na = set(bpy.data.actions)
    bpy.ops.import_scene.gltf(filepath=os.path.join(RT, 'hero_%s.glb' % hid))
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == 'ARMATURE')
    ms = [o for o in new if o.type == 'MESH' and o.vertex_groups]
    for o in new:
        if o.type == 'MESH' and o not in ms:
            bpy.data.objects.remove(o)
    ob = ms[0]
    ob.data.materials.clear()
    ob.data.materials.append(material(sil))
    ob.data.color_attributes[0].name = 'COL'
    for i, u in enumerate(list(ob.data.uv_layers)[:2]):
        u.name = 'UV%d' % i
    root = arm
    while root.parent:
        root = root.parent
    root.location = (at[0], at[1], 0)
    arm['acts'] = {}
    acts = {a.name.split('_' + arm.name)[0].split('.')[0]: a for a in bpy.data.actions if a not in na}
    return arm, acts, root


def clip_at(arm, acts, name, t):
    a = next((v for k, v in acts.items() if k == name or k.startswith(name + '_Arm') or k == name + '_' + arm.name), None)
    if a is None:
        a = next(v for k, v in acts.items() if k.startswith(name))
    ad = arm.animation_data or arm.animation_data_create()
    for tr in list(ad.nla_tracks):
        ad.nla_tracks.remove(tr)
    ad.action = a
    if hasattr(ad, 'action_slot') and a.slots:
        ad.action_slot = a.slots[0]
    fr = t * sc.render.fps / sc.render.fps_base
    sc.frame_set(int(fr), subframe=fr % 1)


def camera(at, dist, az, el, lens=60, ortho=None):
    c = bpy.data.objects.get('cam')
    if not c:
        c = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
        sc.collection.objects.link(c)
        sc.camera = c
    a, b = math.radians(az), math.radians(el)
    d = Vector((math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b)))
    c.location = Vector(at) + d * dist
    c.rotation_mode = 'QUATERNION'
    c.rotation_quaternion = d.to_track_quat('Z', 'Y')
    c.data.lens = lens
    c.data.type = 'ORTHO' if ortho else 'PERSP'
    if ortho:
        c.data.ortho_scale = ortho


def shot():
    p = os.path.join(bpy.app.tempdir, 'f.png')
    sc.render.filepath = p
    bpy.ops.render.render(write_still=True)
    im = bpy.data.images.load(p)
    a = np.empty(im.size[0] * im.size[1] * 4, np.float32)
    im.pixels.foreach_get(a)
    a = a.reshape(im.size[1], im.size[0], 4)[::-1, :, :3]
    bpy.data.images.remove(im)
    return a


def save(rows, path):
    w = max(sum(i.shape[1] for i in r) for r in rows)
    out = []
    for r in rows:
        q = np.concatenate(r, 1)
        out.append(np.pad(q, ((0, 0), (0, w - q.shape[1]), (0, 0))))
    a = np.concatenate(out, 0)[::-1]
    h, w = a.shape[:2]
    im = bpy.data.images.new('o', w, h)
    im.pixels.foreach_set(np.concatenate([a, np.ones((h, w, 1), a.dtype)], 2).astype(np.float32).ravel())
    im.filepath_raw = path
    im.file_format = 'PNG'
    im.save()
    print('SHEET', path)


VIEWS = dict(front=(32, 8), side=(-90, 5), back=(180, 8), game=(196, 17), f0=(0, 5), left=(90, 5), head=(28, 4))
STRIKES = [('run', .0), ('run', .22), ('basic_a', .06), ('basic_a', .16), ('basic_b', .16), ('basic_c', .18), ('cast_1', .3), ('cast_2', .3), ('cast_3', .3), ('ult', .45), ('ult', .8), ('death', 1.2)]


def main():
    a = sys.argv[sys.argv.index('--') + 1:]
    opt = dict(x[2:].split('=') for x in a if x.startswith('--') and '=' in x)
    a = [x for x in a if not x.startswith('--')]
    mode, out = a[0], os.path.abspath(a[1])
    sz = int(opt.get('size', 460))
    if mode in ('turn', 'act', 'strip', 'head'):
        hid = a[2]
        H = HT[hid]
        setup(int(sz * .86) if mode == 'turn' else sz, sz)
        arm, acts, root = load(hid)
        z = float(opt.get('zoom', 1))
        if mode == 'turn':
            clip_at(arm, acts, opt.get('clip', 'idle'), float(opt.get('t', 0)))
            ims = []
            for v in opt.get('views', 'front,side,back,game').split(','):
                camera((0, 0, H * .52), H * 2.35 / z, *VIEWS[v])
                ims.append(shot())
            save([ims], out)
        elif mode == 'head':
            clip_at(arm, acts, 'idle', 0)
            ims = []
            bpy.context.view_layer.update()
            hp = arm.matrix_world @ arm.pose.bones[opt.get('bone', 'head')].matrix.translation
            for v in opt.get('views', 'front,left,back').split(','):
                camera(hp + Vector((0, 0, H * .05)), H * 1.0 / z, *VIEWS[v])
                ims.append(shot())
            save([ims], out)
        else:
            if mode == 'act':
                li = [(c.split('@')[0], float(c.split('@')[1])) for c in a[3:]] or STRIKES
            else:
                act = next(v for k, v in acts.items() if k.startswith(a[3]))
                d = act.frame_range[1] / (sc.render.fps / sc.render.fps_base)
                n = int(a[4]) if len(a) > 4 else 6
                li = [(a[3], d * i / (n - 1 if a[3] not in ('run', 'idle', 'stun') else n)) for i in range(n)]
            ims = []
            for v in opt.get('view', 'front').split(','):
                for c, t in li:
                    clip_at(arm, acts, c, t)
                    camera((float(opt.get('cx', 0)), 0, H * .47), H * 3.3 / z, *VIEWS[v])
                    ims.append(shot())
            k = int(opt.get('cols', 4 if len(ims) > 6 else len(ims)))
            save([ims[i:i + k] for i in range(0, len(ims), k)], out)
        return
    sil = mode == 'silhouette'
    ids = opt.get('ids', ','.join(IDS)).split(',')
    ids = [i for i in ids if os.path.exists(os.path.join(RT, 'hero_%s.glb' % i))]
    az, el = VIEWS[opt.get('view', 'front')]
    if mode in ('lineup', 'silhouette'):
        w, h, mpp = 430, 420, 3.5 / 420
    else:
        w, h, mpp = 250, 210, 2.0 / 150         # a 2 m hero stands 150 px tall
    ims = []
    for hid in ids:
        setup(w, h, sil)
        arm, acts, root = load(hid, sil)
        clip_at(arm, acts, 'idle', 0)
        camera((0, 0, h * mpp * .46), 20, az, el if not sil else 3, ortho=max(w, h) * mpp)
        ims.append(shot())
        bpy.ops.wm.read_factory_settings(use_empty=True)
        globals()['sc'] = bpy.context.scene
    k = 5 if mode != 'small' else 10
    save([ims[i:i + k] for i in range(0, len(ims), k)], out)


main()
