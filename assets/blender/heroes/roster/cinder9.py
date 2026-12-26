"""CINDER-9, the Walking Furnace. Primary shape: a barrel with two chimneys. Secondary: flame arm one side,
mortar the other. Tertiary: grille face, rivets, gauges, valve wheel and a painted fuel drum on the back."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

BRASS = Mat('#c08434', .36, .9, wear=.8, wearcol='#ffd98a', var=.16, cav=.75)
SCORCH = Mat('#8a5a2a', .55, .8, wear=.6, wearcol='#d9a050', var=.2, cav=.7)
STEEL = Mat('#2a2a2e', .45, .85, wear=.7, wearcol='#8f8b86', var=.12)
PLATE = Mat('#3a3a3f', .5, .8, wear=.8, wearcol='#a39d94', var=.14)
CHROME = Mat('#a39e96', .2, .95, wear=.3, var=.05)
GLOW = Mat('#ffc23a', .5, 0, emis=.55, wear=0, cav=0, var=0)
EMBER = Mat('#ff5a0a', .6, 0, emis=.3, wear=0, cav=0, var=.2)
PAINT = Mat('#8c2f1c', .5, .3, team=.95, wear=.8, wearcol='#c9b9a0', var=.12)
RUBBER = Mat('#1a1816', .85, 0, wear=.4, wearcol='#4a4540')
GLASS = Mat('#e8dfc4', .15, 0, emis=.05, wear=0, var=0)


def rig():
    J = dict(hips=(0, 0, .96), spine=(0, 0, 1.06), chest=(0, 0, 1.24), neck=(.13, 0, 1.92), head=(.17, 0, 1.96), top=(.17, 0, 2.3),
             clav=(0, .22, 1.80), upperarm=(0, .64, 1.78), forearm=(-.03, .84, 1.36), hand=(.10, .92, .98), fingers=(.15, .95, .82),
             thigh=(0, .25, .90), shin=(.06, .30, .52), foot=(-.03, .32, .15), toe=(.17, .33, .05), tiptoe=(.32, .33, .04))
    r = Rig(2.4, J)
    r.pauldrons(.35)
    r.follow = 'lr'
    a, b = r.J['forearm_r'], r.J['hand_r']
    r.fd = norm(b - a)
    r.add('muzzle', 'forearm_r', a + r.fd * 1.02)
    r.md = norm(A([.62, .10, .78]))
    r.mo = A([-.02, .52, 2.04])
    r.add('mortar', 'pauld_l', r.mo, r.mo + r.md * .4)
    r.chain('stackl', 'chest', [(-.38, .24, 1.9), (-.44, .27, 2.65)], stiff=.55, damp=.05, grav=0, wind=.1, cols=False)
    r.chain('stackr', 'chest', [(-.38, -.24, 1.9), (-.44, -.27, 2.65)], stiff=.55, damp=.05, grav=0, wind=.1, cols=False)
    r.chain('hose', 'chest', [(-.30, -.52, 1.42), (-.42, -.66, 1.18), (-.34, -.80, 1.02), (-.16, -.88, 1.10)], stiff=.10, damp=.1, cols=False)
    r.chain('tag', 'hips', [(-.36, .16, .98), (-.40, .17, .76), (-.42, .17, .54)], stiff=.05, radius=.04)
    r.caps = [('thigh_l', 'shin_l', .17), ('thigh_r', 'shin_r', .17), ('shin_l', 'foot_l', .17)]
    return r


def ringrivets(c, rx, ry, n, r=.016, a0=0., a1=360.):
    a = np.radians(np.linspace(a0, a1, n, endpoint=abs(a1 - a0) < 360))
    return rivets([(c[0] + rx * math.cos(t), c[1] + ry * math.sin(t), c[2]) for t in a], [(math.cos(t), math.sin(t), 0) for t in a], r, 5)


def build():
    r = rig()
    m = Model(r)
    J = r.J
    # boiler
    pr = [(0, 1.04), (.30, 1.05), (.40, 1.12), (.485, 1.26), (.52, 1.42), (.525, 1.62), (.50, 1.78), (.42, 1.92), (.28, 2.00), (0, 2.02)]
    b = lathe(pr, 22, sharp=70).scale(.92, 1.06, 1).mat(BRASS)
    b.tint('#3a2a1c', lambda V, u: smooth(1.3, 1.04, V[:, 2]) * .75, rough=.7).tint('#2a1d14', lambda V, u: smooth(-.1, -.45, V[:, 0]) * smooth(1.6, 1.95, V[:, 2]) * .6, rough=.75)
    m.add(b.bone('chest'), tag='boiler')
    for z, rr, h in ((1.24, .485, .07), (1.70, .528, .08), (1.90, .45, .05)):
        m.add(band((0, 0, z), (rr * .92, rr * 1.06), h, .022, 22).mat(STEEL).bone('chest'), tag='boiler')
        if z < 1.9:
            m.add(ringrivets((0, 0, z), rr * .92 + .022, rr * 1.06 + .022, 18, .015).mat(BRASS).bone('chest'), tag='boiler')
    # furnace door: ring, bars, fire behind
    c = A([.47, 0, 1.47])
    fire = lathe([(0, 0), (.21, 0)], 14, axis='x').facing((1, 0, 0)).move(*(c - [.005, 0, 0]))
    fire.mat(EMBER).tint('#ffd24a', lambda V, u: smooth(.22, .03, np.linalg.norm(V[:, 1:] - c[1:], axis=1)), emis=.6)
    m.add(fire.bone('chest'), tag='furnace')
    m.add(lathe([(.19, -.06), (.19, .035), (.21, .055), (.26, .055), (.285, .03), (.285, -.10)], 18, axis='x').move(*c).mat(STEEL).bone('chest'), tag='furnace')
    for i in range(5):
        y = (i - 2) * .078
        h = math.sqrt(max(.205 ** 2 - y * y, 0))
        m.add(tube([c + [.03, y, -h], c + [.058, y, 0], c + [.03, y, h]], [.016, .02, .016], 6, 3).mat(PLATE).tint('#ff7a1e', .25, emis=.03).bone('chest'), tag='furnace')
    m.add(ringrivets((0, 0, 0), .245, .245, 9, .015).xf(A([[0, 0, 1], [1, 0, 0], [0, 1, 0]])).rot(0, 0, 0).move(*(c + [.05, 0, 0])).mat(BRASS).bone('chest'), tag='furnace')
    m.add(box(.05, .09, .15, .012).move(*(c + [-.01, .305, 0])).mat(STEEL).bone('chest'), tag='furnace')
    # collar and head: a helmet like a stove, all grille
    m.add(lathe([(.30, 1.95), (.31, 2.0), (.27, 2.05), (.20, 2.05)], 16).move(.12, 0, -.03).mat(STEEL).bone('chest'), tag='head')
    H = J['head']
    dome = lathe([(.185, .0), (.205, .02), (.205, .17), (.19, .25), (.13, .315), (0, .34)], 14, sq=2.6, sharp=55).scale(1.05, .98, 1).move(*H).mat(PLATE)
    m.add(dome.bone('head'), tag='head')
    m.add(band(H + [0, 0, .20], (.213, .20), .035, .02, 14).mat(BRASS).bone('head'), tag='head')
    face = H + [.205, 0, .10]
    m.add(box(.03, .27, .15, .01).move(*(face + [0, 0, -.005])).mat(GLOW).tint('#ff7a14', lambda V, u: smooth(.05, .13, np.abs(V[:, 1])) * .8).bone('head'), tag='head')
    for i in range(6):
        y = (i - 2.5) * .050
        m.add(box(.05, .017, .17, .005).rot(roll=(i - 2.5) * 3).move(*(face + [.012 - abs(i - 2.5) * .006, y, -.01])).mat(STEEL).bone('head'), tag='head')
    m.add(prism([(-.17, 0), (.17, 0), (.19, .055), (0, .03), (-.19, .055)], .09, .01).rot(yaw=90).move(*(face + [.005, 0, .075])).mat(BRASS).bone('head'), tag='head')
    m.add(box(.10, .30, .06, .014).move(*(face + [-.01, 0, -.115])).mat(BRASS).bone('head'), tag='head')
    m.add(prism([(-.13, 0), (-.06, .13), (.08, .16), (.16, .07), (.15, -.02)], .035, .008).move(*(H + [-.02, 0, .30])).mat(PAINT).bone('head'), tag='head')
    m.add(lathe([(.05, 0), (.055, .03), (.03, .05), (0, .05)], 10).rot(roll=-90).move(*(H + [.02, .19, .10])).mat(BRASS).bone('head'), both=True, tag='head')
    # chimneys
    for s, n in ((1, 'stackl0'), (-1, 'stackr0')):
        L = [(.10, -.16), (.135, -.12), (.135, -.06), (.105, -.03), (.10, .36), (.115, .38), (.115, .43), (.10, .45), (.105, .56), (.155, .66), (.165, .74), (.135, .76), (.10, .66), (.0, .62)]
        q = lathe(L, 12).mat(STEEL).tint('#c06a2a', lambda V, u: smooth(.30, .55, V[:, 2]) * .35).tint('#120f0e', lambda V, u: smooth(.66, .76, V[:, 2]) * .8, rough=.9)
        q.tint('#ff6a14', lambda V, u: (V[:, 2] > .60) * (np.hypot(V[:, 0], V[:, 1]) < .101), emis=.4)
        m.add(q.rot(pitch=-5, roll=-s * 3).move(-.38, s * .24, 1.9).bone(n), tag='stacks')
        m.add(lathe([(.118, .10), (.135, .11), (.135, .16), (.118, .17)], 12).mat(BRASS).rot(pitch=-5, roll=-s * 3).move(-.38, s * .24, 1.9).bone(n), tag='stacks')
        # elbow pipe into the boiler
        m.add(tube([(-.36, s * .24, 1.80), (-.42, s * .25, 1.60), (-.44, s * .28, 1.42), (-.36, s * .32, 1.26)], .065, 8, 7, caps='oo').mat(BRASS).bone('chest'), tag='stacks')
    # fuel drum between the pipes, painted; gauge and valve wheel
    dr = lathe([(0, -.24), (.15, -.24), (.17, -.21), (.17, .21), (.15, .24), (0, .24)], 14).move(-.52, 0, 1.52).mat(PAINT)
    m.add(dr.bone('chest'), tag='drum')
    for z in (-.15, .15):
        m.add(band((-.52, 0, 1.52 + z), (.172, .172), .035, .014, 14).mat(STEEL).bone('chest'), tag='drum')
    fl = [(0, -.105), (.05, -.085), (.068, -.03), (.045, .02), (.05, .06), (.018, .035), (.0, .12), (-.03, .05), (-.045, .06), (-.066, -.02), (-.05, -.085)]
    m.add(prism(fl, .016, .004).rot(yaw=90).move(-.692, 0, 1.52).mat(Mat('#ffe2ae', .5, 0)).bone('chest'), tag='drum')
    m.add(lathe([(.085, 0), (.09, .03), (.07, .04), (.065, .028), (0, .028)], 12).rot(pitch=-90).move(-.50, 0, 1.86).mat(BRASS).tint('#f2e6c4', lambda V, u: (np.linalg.norm(V[:, 1:] - [0, 1.86], axis=1) < .066) * 1., metal=0, emis=.04).bone('chest'), tag='drum')
    m.add(box(.012, .012, .055, .003).rot(roll=-40).move(-.533, .012, 1.875).mat(PAINT).bone('chest'), tag='drum')
    w = join([ring(.085, .013, 12, 5, axis='x')] + [tube([(0, 0, 0), (0, math.cos(t) * .08, math.sin(t) * .08)], .009, 4, caps='oo') for t in (0, 2.1, 4.2)] + [ball(.024, 6, 4)])
    m.add(w.move(-.50, -.0, 1.22).mat(Mat('#b03a1c', .5, .4, wear=.8, wearcol='#e8b070')).bone('chest'), tag='drum')
    # pelvis and skirt plates
    m.add(lathe([(0, .86), (.24, .86), (.30, .90), (.30, 1.0), (.36, 1.04), (.36, 1.08), (0, 1.08)], 14, sq=2.6).scale(.9, 1.08, 1).mat(STEEL).bone('hips'), tag='hips')
    for a in (0, 62, -62, 180):
        q = box(.045, .26, .24, .012, taper=(1, .85)).move(.36, 0, .93).rot(pitch=0, yaw=a)
        m.add(q.scale(.95, 1.05, 1).mat(BRASS if a else SCORCH).bone('hips'), tag='hips')
    m.add(ribbon([(-.40, .16, 1.0), (-.42, .16, .8), (-.43, .16, .54)], [.10, .10, .09], side=(0, -1, 0), nu=3, nv=6, thick=.014).mat(PAINT).tint(None, 1, metal=0., rough=.8).chain(['tag0', 'tag1'], lambda V, u: u[:, 1]), tag='hips')
    m.add(box(.03, .22, .05, .008).move(-.43, .16, .545).mat(BRASS).bone('tag1'), tag='hips')
    m.add(box(.012, .035, .30, .003).move(-.437, .16, .74).mat(Mat('#ffe2ae', .7, 0)).chain(['tag0', 'tag1'], lambda V, u: (1.0 - V[:, 2]) / .46), tag='hips')
    # legs: pistons in heavy stove-iron boots
    for sd in ('l',):
        t, k, f, o = J['thigh_l'], J['shin_l'], J['foot_l'], J['toe_l']
        m.add(ball((.15, .15, .15), 12, 7).move(*t).mat(STEEL).bone('thigh_l'), both=True, tag='legs')
        d = norm(k - t)
        m.add(lathe([(.09, 0), (.12, .02), (.125, .20), (.10, .24), (.08, .36)], 10).place(t, (1, 0, 0), d).mat(PLATE).bone('thigh_l'), both=True, tag='legs')
        m.add(tube([t + [-.13, .03, -.05], k + [-.12, .02, .05]], .03, 7, 2, caps='rr').mat(CHROME).bone('thigh_l'), both=True, tag='legs')
        m.add(lathe([(.0, -.13), (.09, -.13), (.105, -.10), (.105, .10), (.09, .13), (0, .13)], 12, axis='y').move(*k).mat(BRASS).bone('shin_l'), both=True, tag='legs')
        q = lathe([(.115, .0), (.17, .05), (.205, .20), (.215, .30), (.19, .36), (0, .36)], 12, sq=3.).place(k + [0, 0, -.02], (1, 0, 0), norm(f - k)).mat(PLATE)
        m.add(q.bone('shin_l'), both=True, tag='legs')
        m.add(limb_plate(k + [.03, 0, .07], k + (f - k) * .75, .15, .20, 130, (1, 0, 0), thick=.03, nu=6, nv=4, point=.03, ridge=.1).mat(BRASS).bone('shin_l'), both=True, tag='legs')
        m.add(box(.03, .10, .025, .006).move(*(k + [.21, 0, -.16])).mat(GLOW).bone('shin_l'), both=True, tag='legs')
        m.add(box(.03, .10, .025, .006).move(*(k + [.218, 0, -.21])).mat(GLOW).bone('shin_l'), both=True, tag='legs')
        # exhaust on the calf for the jet boost
        m.add(lathe([(.045, 0), (.05, .02), (.075, .10), (.06, .10), (.0, .05)], 9).rot(pitch=205).move(*(k + [-.20, 0, -.10])).mat(STEEL).tint('#ff7a1e', lambda V, u: (np.linalg.norm(V - (k + [-.215, 0, -.145]), axis=1) < .035) * 1., emis=.4).bone('shin_l'), both=True, tag='legs')
        m.add(box(.36, .33, .13, .03, taper=(.82, .86)).move(f[0] + .06, f[1], .066).mat(STEEL).bone('foot_l'), both=True, tag='legs')
        for i in (-1, 0, 1):
            m.add(box(.18, .10, .10, .022, taper=(.7, .85)).move(o[0] + .10, o[1] + i * .112, .052).mat(BRASS if i == 0 else PLATE).bone('toe_l'), both=True, tag='legs')
        m.add(box(.13, .16, .09, .02).move(f[0] - .15, f[1], .046).mat(PLATE).bone('foot_l'), both=True, tag='legs')
    # arms
    for sd in 'lr':
        u, e, h = J['upperarm_' + sd], J['forearm_' + sd], J['hand_' + sd]
        m.add(ball(.17, 12, 7).move(*u).mat(STEEL).bone('pauld_' + sd), tag='arms')
        m.add(lathe([(.10, .04), (.115, .06), (.115, .28), (.10, .30), (.085, .42)], 10).place(u, (1, 0, 0), norm(e - u)).mat(PLATE).bone('upperarm_' + sd), tag='arms')
        m.add(lathe([(0, -.13), (.09, -.13), (.11, -.10), (.11, .10), (.09, .13), (0, .13)], 10, axis='x').move(*e).mat(BRASS).bone('forearm_' + sd), tag='arms')
    # right pauldron: brass dome with paint rim. left: mortar cradle
    d = norm(J['forearm_r'] - J['upperarm_r'])
    dome = lathe([(.27, -.10), (.285, -.06), (.27, .05), (.21, .16), (.11, .22), (0, .235)], 14, sharp=50).place(J['upperarm_r'], (1, 0, 0), norm(A([0, -.55, 1.]))).mat(BRASS)
    dome.tint(None, lambda V, u: ((V - J['upperarm_r']) @ norm(A([0, -.55, 1.])) < -.055) * 1., team=1.)
    m.add(dome.bone('pauld_r'), tag='arms')
    m.add(ringrivets((0, 0, .0), .285, .285, 10, .017).place(J['upperarm_r'], (1, 0, 0), norm(A([0, -.55, 1.]))).mat(STEEL).bone('pauld_r'), tag='arms')
    m.add(box(.30, .24, .20, .03).move(-.02, .60, 1.94).mat(SCORCH).bone('pauld_l'), tag='mortar')
    m.add(lathe([(0, -.17), (.06, -.17), (.06, .17), (0, .17)], 8, axis='y').move(-.02, .54, 2.04).mat(CHROME).bone('pauld_l'), tag='mortar')
    M = [lathe([(0, -.17), (.11, -.17), (.155, -.12), (.165, -.02), (.155, .02), (.14, .05), (.135, .34), (.165, .37), (.175, .47), (.155, .50), (.12, .49), (.11, .30), (0, .28)], 14).mat(STEEL)
         .tint('#ff7a1e', lambda V, u: (V[:, 2] < .31) * (V[:, 2] > .27) * (np.hypot(V[:, 0], V[:, 1]) < .112), emis=.45)]
    M += [band((0, 0, .16), (.140, .140), .07, .02, 14).mat(PAINT), band((0, 0, -.05), (.166, .166), .05, .012, 14).mat(BRASS)]
    for q in M:
        m.add(q.place(r.mo, (0, 1, 0), r.md).bone('mortar'), tag='mortar')
    # flame arm, built along +X from the elbow
    F = [lathe([(.10, .06), (.15, .10), (.155, .34), (.12, .38), (.10, .62), (.13, .64), (.13, .69), (.095, .71)], 12, axis='x').mat(PLATE),
         lathe([(.09, .68), (.10, .80), (.155, .96), (.165, 1.0), (.14, 1.0), (.08, .84), (0, .82)], 12, axis='x').mat(STEEL).tint('#d0501a', lambda V, u: smooth(.8, 1., V[:, 0]) * .5).tint('#ffb52e', lambda V, u: (V[:, 0] < .87) * (V[:, 0] > .81) * (np.hypot(V[:, 1], V[:, 2]) < .085), emis=.6)]
    for x in (.14, .30):
        F.append(ring(.158, .018, 12, 4, axis='x').move(x).mat(BRASS))
    for t in (55, 125, 270):
        F.append(tube([(.36, .13, 0), (.48, .165, 0), (.68, .165, 0), (.82, .12, 0)], .022, 6, 6).rot(roll=t).mat(BRASS))
    F.append(lathe([(0, -.15), (.055, -.15), (.07, -.12), (.07, .12), (.055, .15), (0, .15)], 10, axis='x').move(.24, 0, .205).mat(PAINT))
    F.append(tube([(.38, 0, .20), (.52, 0, .20), (.60, 0, .12)], .02, 6, 5).mat(BRASS))
    for i in range(4):
        F.append(box(.05, .035, .025, .005).move(.45 + i * .045 - .01, 0, -.118).mat(GLOW))
    R = frame(r.fd, (1, 0, .3))
    for q in F:
        m.add(q.xf(R, J['forearm_r']).bone('forearm_r'), tag='flamer')
    hs = [c_ for c_ in r.chains if c_['names'][0] == 'hose0'][0]
    ho = tube(hs['pts'], .042 * (1 + .14 * (np.arange(19) % 2)), 7, 19, caps='oo', sharp=50).mat(RUBBER)
    m.add(ho.chain(hs['names'], lambda V, u: np.argmin(np.linalg.norm(V[:, None] - resample(hs['pts'], 31)[None], axis=2), 1) / 30.).mixw('forearm_r', lambda V, u: smooth(.72, 1., np.argmin(np.linalg.norm(V[:, None] - resample(hs['pts'], 31)[None], axis=2), 1) / 30.)), tag='flamer')
    # left: three-fingered smelter claw
    e, h = J['forearm_l'], J['hand_l']
    d = norm(h - e)
    m.add(lathe([(.09, .06), (.14, .10), (.165, .30), (.16, .36), (.10, .40)], 12, sq=2.8).place(e, (1, 0, 0), d).mat(PLATE).bone('forearm_l'), tag='claw')
    m.add(band((0, 0, .31), (.166, .166), .06, .018, 12).place(e, (1, 0, 0), d).mat(BRASS).bone('forearm_l'), tag='claw')
    m.add(ball(.10, 10, 6).move(*(h + d * .02)).mat(STEEL).bone('hand_l'), tag='claw')
    R = frame(d, (0, -1, .3))
    for a in (90, 210, 330):
        pts = [(.02, 0, .08), (.10, 0, .155), (.21, 0, .15), (.31, 0, .07)]
        m.add(tube(pts, [(.045, .035), (.045, .038), (.038, .03), (.012, .01)], 6, 7, sect=4, up=(0, 0, 1), sharp=50).mat(BRASS).grad('#2a2420', (.2, 0, 0), (.32, 0, 0), .8).rot(roll=a).xf(R, h).bone('hand_l'), tag='claw')
    m.add(ball(.05, 8, 5).move(.09, 0, 0).mat(GLOW).xf(R, h).bone('hand_l'), tag='claw')
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(0, 0, -.05), sp=(6, 2, 0), hd=(0, 0, 0), hf=.2, R=(.55, .22, -.62), Rp=(-1, .7, -.3), L=(.28, .34, -.80), Lp=(-.8, .9, 0), fr=(-.10, .04, 0, 0, 14), fl=(.12, .04, 0, 0, 14))


def clips(r):
    S = stance()
    r.extra = lambda clip, t, u, p: {'mortar': (-r.md * float(p['a1'][0]) * .2, eul(0, float(p['a2'][0]), 0))}
    r.knee_out = .25
    L = library(r, S, idle_T=2.0, breathe=.8, death='front', idle=lambda u, s, c: dict(hips=(0, 0, .006 * math.sin(6 * math.pi * u)), sp=(0, .5 * math.sin(8 * math.pi * u), 0), a2=2 * s))

    def arms(u, c, s, b):
        return dict(R=(.52 - .16 * c, .24, -.60 + .05 * b), Rp=(-1, .7, -.3), L=(.28 + .42 * c, .30, -.74 + .14 * max(c, 0)), Lp=(-.8, .9, 0))
    L['run'] = gait(r, S, duty=.30, reach=1.18, lean=13, bounce=.05, sway=.085, twist=12, chest=12, crouch=.13, lift=.28, arms=arms, roll=8, kick=38, head=2)
    aim = dict(R=(.93, -.06, -.16), Rp=(-.4, 1, -.5), Rs=.6)

    def jet(sy, z0, y0, y1):
        return Clip(.5, [(0, dict(hips=(-.03, 0, -.08), sp=(-8 + sy, 4, 0), **{**aim, 'R': (.72, .12, -.35)})), (.06, dict(hips=(-.06, 0, -.10), sp=(-14 + sy, 2, 0), R=(.60, .16, -.38))),
                         (.13, dict(hips=(.05, 0, -.12), hr=(6, 5, 0), sp=(12 + sy, 8, 0), R=(.94, y0, z0), L=(.45, .42, -.55))), (.2, dict(R=(.89, (y0 + y1) / 2, z0 + .02), hips=(.03, 0, -.12))),
                         (.27, dict(R=(.94, y1, z0))), (.34, dict(R=(.90, (y0 + y1) / 2, z0 + .02), hips=(.02, 0, -.11))), (.42, dict(R=(.92, y0, z0), sp=(8 + sy, 7, 0))), (.5, dict(R=(.84, 0, -.24)))], lag=.01)
    L['basic_a'], L['basic_b'], L['basic_c'] = jet(0, -.13, -.12, .02), jet(8, -.10, -.02, -.16), jet(-6, -.16, .06, -.10)
    # mortar: squat, thump, whole body rocks back
    L['cast_1'] = Clip(.65, [(0, 'S'), (.14, dict(hips=(.02, 0, -.20), sp=(-10, 16, 0), hd=(0, -6, 0), L=(.5, .5, -.45), a2=-8)), (.2, dict(hips=(-.05, 0, -.26), sp=(-14, -10, -4), a1=1., a2=0., cl=-10, fr=(-.22, .06, 0, 0, 14), L=(.55, .65, -.3))),
                             (.29, dict(hips=(-.07, 0, -.20), sp=(-10, -14, -4), a1=.7)), (.45, dict(a1=.1, sp=(-2, 6, 0))), (.65, 'S')])
    # slag vent: arms in, then boiler doors thrown open to the sides
    L['cast_2'] = Clip(.65, [(0, 'S'), (.16, dict(hips=(0, 0, -.28), sp=(0, 30, 0), R=(.45, -.1, -.55), L=(.45, -.1, -.6), hd=(0, 8, 0))), (.27, dict(hips=(.02, 0, .02), sp=(0, -20, 0), R=(.1, .85, -.12), L=(.1, .85, -.05), hd=(0, -16, 0), cr=12, cl=12)),
                             (.4, dict(R=(.06, .88, -.08), L=(.06, .88, 0), sp=(0, -23, 0))), (.65, 'S')], wind=lambda t: (0, 0, 8 if .2 < t < .4 else 0))
    # jet boost
    L['cast_3'] = Clip(.7, [(0, 'S'), (.13, dict(hips=(0, 0, -.34), hr=(0, 14, 0), sp=(0, 18, 0), R=(-.2, .4, -.8), L=(-.2, .4, -.8))),
                            (.26, dict(hips=(.10, 0, .10), hr=(0, 26, 0), sp=(0, -6, 0), hd=(0, -8, 0), R=(-.55, .45, -.65), L=(-.55, .45, -.65), fr=(-.35, .06, .10, 52, 10), fl=(-.22, .06, .18, 50, 10))),
                            (.45, dict(hr=(0, 18, 0), fr=(-.2, .06, .2, 40, 10), fl=(.1, .06, .26, 30, 10))), (.7, dict(hr=(0, 6, 0), fr=(-.05, .06, .16, 26, 10), fl=(.12, .06, .14, 16, 10), R=(.3, .4, -.7), L=(.3, .4, -.7)))], wind=lambda t: (-6, 0, -8) if t > .13 else (0, 0, 0), clamp=False)
    # meltdown: brace, both arms on the beam, slow sweep
    L['ult'] = Clip(1.4, [(0, 'S'), (.22, dict(hips=(-.08, 0, -.20), sp=(-26, 10, 0), R=(.35, .30, -.5), L=(.5, .1, -.4), hd=(0, 4, 0), fr=(-.32, .10, 0, 0, 24), fl=(.26, .06, 0, 0, 6))),
                          (.42, dict(hips=(.03, 0, -.24), sp=(16, 10, 0), R=(.90, -.16, -.10), Rs=.6, Rp=(-.4, 1, -.5), L=(.72, -.42, -.18), Lp=(-.4, 1, -.4))),
                          (.62, dict(sp=(22, 9, 0), R=(.86, -.12, -.08))), (.85, dict(sp=(8, 11, 0), R=(.92, -.16, -.10))), (1.08, dict(sp=(-4, 9, 0), R=(.86, -.12, -.08))), (1.25, dict(sp=(4, 10, 0), R=(.88, -.14, -.12))), (1.4, dict(sp=(6, 10, 0)))])
    L['death'] = Clip(1.2, [(0, 'S'), (.1, dict(hips=(-.06, 0, -.04), sp=(8, -14, 6), hd=(0, -18, 0), R=(.2, .6, -.4), L=(.2, .7, -.3))), (.36, dict(hips=(-.10, 0, -.40), hr=(6, -4, 6), sp=(6, 18, 8), hd=(6, 22, 8), fr=(.12, .16, 0, 0, 24), fl=(.2, .16, 0, 0, 24))),
                            (.6, dict(hips=(-.30, .02, -.72), hr=(8, -14, 8), sp=(8, 30, 10), hd=(10, 40, 12), R=(.62, .62, -.32), L=(.1, .8, -.45), fr=(.42, .22, .02, -28, 30), fl=(.40, .2, .02, -24, 26))),
                            (.72, dict(hips=(-.30, .02, -.69), sp=(8, 26, 10))), (.88, dict(hips=(-.30, .02, -.73), sp=(9, 34, 12), hd=(14, 52, 16))), (1.2, dict(sp=(9, 38, 13)))], settle=True)
    L['victory'] = Clip(1.7, [(0, 'S'), (.25, dict(hips=(0, 0, -.18), sp=(0, 20, 0))), (.5, dict(hips=(0, 0, .0), sp=(0, -16, 0), hd=(0, -12, 0), R=(.1, .30, .92), Rp=(-.2, 1, 0), L=(.1, .8, -.1), Lp=(-.3, .5, -.9), cr=14)),
                              (.75, dict(R=(.14, .34, .86), a1=.8)), (.95, dict(R=(.1, .3, .92), a1=0)), (1.7, {})])
    return L
