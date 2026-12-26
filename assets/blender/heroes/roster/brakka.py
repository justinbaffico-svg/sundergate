"""BRAKKA, the Siegebreaker. Primary shape: a hunched wedge dragged to one side by the ram arm.
Secondary: hexagonal basalt columns growing off the back. Tertiary: ram skull, chains, tiny horned helm."""
from sgkit.mesh import *
from sgkit.sdf import Sculpt
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

BASALT = Mat('#37332f', .82, 0, wear=.5, wearcol='#8a7c6c', var=.16, vfreq=5)
BASALT2 = Mat('#24211f', .8, 0, wear=.5, wearcol='#6d6358', var=.14, vfreq=6)
IRON = Mat('#4b4a4d', .42, .85, wear=.75, wearcol='#b9b2a6', var=.12, cav=.6)
DARK = Mat('#232226', .5, .8, wear=.6, wearcol='#7d776e', var=.1)
RUST = Mat('#6a3f27', .7, .5, wear=.5, wearcol='#b58a5e', var=.2)
LAVA = Mat('#ff5a0c', .6, 0, emis=.2, wear=0, cav=0, var=.1)
HOT = Mat('#ffb03a', .5, 0, emis=.45, wear=0, cav=0, var=0)
CLOTH = Mat('#5a2a1a', .9, 0, team=.9, wear=.25, var=.12)


def rig():
    J = dict(hips=(-.02, 0, 1.04), spine=(-.04, 0, 1.22), chest=(0, 0, 1.5), neck=(.3, 0, 1.92), head=(.42, 0, 1.96), top=(.5, 0, 2.3),
             clav=(.06, .16, 1.84), upperarm=(.04, .62, 1.84), forearm_l=(-.04, .93, 1.36), hand_l=(.16, 1.0, .92), fingers_l=(.24, 1.02, .72),
             forearm_r=(-.05, -.98, 1.38), hand_r=(.2, -1.1, .84), fingers_r=(.38, -1.18, .46),
             thigh=(0, .3, .98), shin=(.1, .37, .56), foot=(-.04, .4, .16), toe=(.2, .43, .06), tiptoe=(.36, .44, .05))
    r = Rig(2.6, J)
    r.pauldrons(.45)
    r.follow = 'lr'
    r.noclamp = ('ram',)
    a, b = r.J['forearm_r'], r.J['hand_r']
    d = norm(b - a)
    r.ram0, r.ramd = a, d
    r.add('ram', 'forearm_r', a + d * .5, a + d * 1.2)
    r.add('muzzle', 'ram', a + d * 1.3)
    r.chain('banner', 'hips', [(-.42, 0, 1.02), (-.52, 0, .78), (-.56, 0, .52), (-.58, 0, .26)], stiff=.05, radius=.05)
    r.chain('dangle', 'chest', [(-.30, .50, 1.62), (-.42, .54, 1.36), (-.46, .56, 1.1), (-.46, .57, .86)], stiff=.015, damp=.05, radius=.05)
    r.caps = [('thigh_l', 'shin_l', .2), ('thigh_r', 'shin_r', .2), ('hips', 'chest', .3), ('shin_l', 'foot_l', .16), ('shin_r', 'foot_r', .16)]
    return r


def ram(r):
    """Built along +X from the elbow, then placed along the forearm."""
    P = []
    prof = [(.0, -.2), (.17, -.2), (.21, -.16), (.21, -.08), (.185, -.06), (.185, .02), (.25, .06), (.25, .16), (.215, .19), (.215, .3), (.27, .34), (.27, .46), (.23, .5), (.0, .5)]
    P.append(lathe(prof, 12, axis='x', sq=3.2).mat(IRON).bone('forearm_r'))
    for x in (.11, .40):
        P.append(ring(.255 if x < .3 else .275, .022, 12, 4, axis='x').move(x).mat(DARK).bone('forearm_r'))
        a = np.radians(np.arange(8) * 45 + 22.5)
        rr = .262 if x < .3 else .283
        P.append(rivets([(x, math.cos(t) * rr, math.sin(t) * rr) for t in a], [(0, math.cos(t), math.sin(t)) for t in a], .026).mat(RUST).bone('forearm_r'))
    # molten slots between the ribs
    for t in range(6):
        P.append(box(.13, .05, .02, .006).move(0, 0, .219).rot(roll=t * 60 + 30).move(.245).mat(HOT).bone('forearm_r'))
    # piston rod and head
    P.append(lathe([(.12, .3), (.12, .78)], 10, axis='x').mat(Mat('#8d8a86', .25, .95, wear=.3)).bone('ram'))
    P.append(lathe([(0, .54), (.24, .54), (.3, .58), (.33, .64), (.33, .86), (.29, .92), (.0, .93)], 12, axis='x', sq=3.4).mat(IRON).bone('ram'))
    for x in (.63, .87):
        P.append(ring(.335, .026, 12, 4, axis='x', sect=4).move(x).mat(DARK).bone('ram'))
    P.append(ring(.337, .012, 12, 4, axis='x').move(.75).scale(4, 1, 1, at=(.75, 0, 0)).mat(HOT).bone('ram'))
    # ram skull
    s = Sculpt(.05)
    s.path([(.88, 0, .09), (1.06, 0, .05), (1.27, 0, -.12)], [.21, .185, .115], 'ram', 0)
    s.ell((1.3, 0, -.15), (.1, .13, .09), 'ram', 0)
    s.both('ell', (1.06, .15, .14), (.13, .07, .06), bone='ram', mat=0, k=.03)
    s.both('ell', (1.12, .165, .055), (.055, .05, .04), bone='ram', mat=0, k=.02, op='-')
    s.both('ell', (1.36, .06, -.13), (.05, .03, .03), bone='ram', mat=0, k=.02, op='-')
    s.box((1.28, 0, -.215), (.13, .1, .022), .01, 'ram', 0, .02, op='-')
    P.append(s.mesh([IRON], 640, .017, sharp=50))
    for sg in (1, -1):
        P.append(ball((.035, .025, .022), 8, 5).move(1.115, sg * .142, .055).mat(HOT).bone('ram'))
        a = np.linspace(-.5, 5.0, 17)
        rad = np.linspace(.17, .055, 17)
        path = np.stack([.98 - np.sin(a) * rad * 1.0, sg * (.17 + np.linspace(0, .2, 17)), .17 - .13 + np.cos(a) * rad * 1.15 + .02], 1)
        rr = np.linspace(.085, .018, 17) * (1 + .13 * (np.arange(17) % 2))
        P.append(tube(path, rr, 7, caps='fp', sharp=50).mat(Mat('#8b7f6c', .6, .3, wear=.7, wearcol='#d8c9a8', var=.1)).grad('#3a332c', (.98, sg * .17, .2), (.98, sg * .4, .05), .5).bone('ram'))
    R = frame(r.ramd, (1, 0, .4))
    for p in P:
        p.scale(1.06, 1.2, 1.2)
        p.xf(R, r.ram0)
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    # molten body, only seen between the slabs
    s = Sculpt(.12)
    s.path([(-.02, 0, 1.0), (-.06, 0, 1.3), (-.02, 0, 1.62)], [.33, .38, .47], ['hips', 'spine'])
    s.ell((-.02, 0, 1.74), (.47, .66, .40), 'chest')
    s.ell((-.18, 0, 1.92), (.32, .46, .26), 'chest')
    s.cone((.1, 0, 1.86), (.34, 0, 2.0), .24, .17, 'neck')
    for sd, k in (('l', 1.), ('r', 1.08)):
        s.cone(J['clav_' + sd] + [-.05, 0, 0], J['upperarm_' + sd], .24, .25 * k, 'clav_' + sd)
        s.cone(J['upperarm_' + sd], J['forearm_' + sd], .23 * k, .155, 'upperarm_' + sd)
        s.cone(J['forearm_' + sd], J['hand_' + sd], .16, .19, 'forearm_' + sd)
    s.both('cone', J['thigh_l'], J['shin_l'], .25, .18, bone='thigh_l')
    s.both('cone', J['shin_l'], J['foot_l'] + [0, 0, .02], .19, .20, bone='shin_l')
    s.both('ell', J['foot_l'] + [.1, 0, -.06], (.27, .19, .13), bone='foot_l')
    body = s.mesh([LAVA], 6500, .03)
    lava = body.copy().decimate(1000)
    lava.V -= vnormals(lava.V, lava.F) * .045
    lava.V[:, 2] = np.maximum(lava.V[:, 2], .012)
    glow = noise(lava.V, 3.2, 4, 2)
    lava.tint('#ffa02a', smooth(0, .5, glow), emis=.28).tint('#a81f03', smooth(-.1, .4, -glow), emis=.12)
    lava.tint('#ff8a1c', lambda V, u: smooth(.55, .15, np.linalg.norm(V - [.4, 0, 1.55], axis=1)), emis=.4)
    m.add(lava, tag='lava')
    keep = lambda V: (V[:, 2] > .05) & ~((V[:, 1] < -.9) & (V[:, 2] < 1.3) & (V[:, 0] > -.3))
    slabs = crack_plates(body, 68, .10, .0, .018, 5, density=lambda V: 1 + .7 * smooth(1.1, .3, V[:, 2]) + .4 * smooth(.2, .5, V[:, 0]), keep=keep, maxpts=8, top=.88)
    rs = np.random.RandomState(3)
    for i, p in enumerate(slabs):
        p.V[:, 2] = np.maximum(p.V[:, 2], .0)
        p.mat(BASALT if rs.rand() < .65 else BASALT2)
        # heat bleeding up from the cracks
        d = (p.V - p.center) @ p.normal
        p.tint('#a8380c', smooth(.0, -.05, d) * .8, emis=.05)
        m.add(p, tag='slabs')
    # basalt columns: hexagonal pipes growing out of the back and left shoulder
    hexa = [(math.cos(a), math.sin(a)) for a in np.radians(np.arange(6) * 60 + 8)]
    cols = [(-.32, -.12, 2.0, .78, .15), (-.34, .15, 2.0, .66, .14), (-.28, .38, 1.98, .60, .13), (-.30, -.38, 1.98, .52, .13), (-.52, 0, 1.82, .62, .13), (-.52, -.24, 1.80, .42, .105),
            (-.52, .24, 1.8, .40, .105), (-.12, .22, 2.08, .32, .11), (-.12, -.24, 2.08, .34, .115), (-.14, 0, 2.1, .40, .11), (-.55, .42, 1.66, .3, .09), (-.55, -.42, 1.66, .32, .09), (-.62, .1, 1.62, .34, .09), (-.62, -.12, 1.6, .3, .09)]
    for i, (x, y, z, L, w) in enumerate(cols):
        d = norm([-.62 - .5 * (1.95 - z), y * 1.1, 1.0])
        p0 = A([x, y, z]) - d * .22
        o = [(a * rs.uniform(.92, 1.08), b * rs.uniform(.92, 1.08)) for a, b in hexa]
        q = tube([p0, p0 + d * (L * .62), p0 + d * (L + .16), p0 + d * (L + .19)], [w * 1.04, w, w * .96, w * .8], n=4, sect=o, caps='of', sharp=62, linear=True)
        # sheared tops read as snapped rock
        q.V += np.outer(smooth(L * .8, L + .1, (q.V - p0) @ d) * ((q.V - p0) @ norm([.5, rs.uniform(-.6, .6), 0])), d) * .5
        q.mat(BASALT2 if i % 3 else BASALT).grad('#9a8c7a', p0 + d * L * .5, p0 + d * (L + .2), .45).tint('#ff5a0c', smooth(.30, .17, (q.V - p0) @ d) * .9, emis=.10)
        m.add(q.bone('chest'), tag='columns')
    # collar of iron, and chains wrapped over the shoulders
    for sg in (1, -1):
        a = np.linspace(0, TAU, 40)
        path = np.stack([np.cos(a) * .46 + .0, sg * (.50 + .10 * np.sin(a)), 1.84 + np.sin(a) * .40], 1)
        m.add(links(path, .062, .022, 21).mat(IRON).mottle('#6a3f27', 6, .1, .5, .6, rough=.7).blend('chest', 'pauld_' + 'rl'[sg > 0], .35), tag='chains')
    path = resample([(.46, .46, 1.62), (.56, .16, 1.42), (.54, -.18, 1.36), (.42, -.46, 1.5)], 20)
    m.add(links(path, .062, .022, 9).mat(IRON).bone('chest'), tag='chains')
    dg = [c for c in r.chains if c['names'][0] == 'dangle0'][0]
    m.add(links(resample(dg['pts'], 12), .062, .022, 7).mat(IRON).mottle('#6a3f27', 6, .1, .5, .6).chain(dg['names'], lambda V, u: (1.62 - V[:, 2]) / .76), tag='chains')
    m.add(rock((.17, .17, .2), 8, 14, .02).move(-.46, .57, .80).mat(IRON).bone('dangle2'), tag='chains')
    # iron shoulder plate on the ram side
    for k in range(3):
        a0, a1 = 25, 155
        rr = .40 - k * .035
        rows = []
        for v, (yy, rad) in enumerate(((0, rr * .55), (.10, rr * .92), (.21, rr))):
            t = np.radians(np.linspace(a0 - 25, a1 + 25, 7))
            rows.append(np.stack([np.cos(t) * rad, np.full(7, yy - v * .0), np.sin(t) * rad], 1))
        q = orient(sheet(rows, 11, 4, .035, sharp=40)).scale(1, -1, 1)
        d = norm(J['forearm_r'] - J['upperarm_r'])
        R = np.stack([[1, 0, 0], -d, np.cross([1, 0, 0], -d)], 1)
        q.xf(R, J['upperarm_r'] + d * (.13 * k - .06))
        q.mat(IRON if k % 2 == 0 else DARK).tint(None, lambda V, u: smooth(.82, .95, u[:, 1]) * .9, team=1.) .tint('#c9a26a', lambda V, u: smooth(.82, .95, u[:, 1]) * .6)
        m.add(q.bone('pauld_r'), tag='pauldron')
    # left fist: hewn blocks
    f, h = J['fingers_l'], J['hand_l']
    d = norm(f - h)
    R = frame(d, (.9, .1, .35))
    fist = [rock((.27, .33, .2), 21, 14, .022).move(.08)]
    for i in range(4):
        y = -.13 + i * .087
        fist += [rock((.15, .082, .12), 30 + i, 12, .012).move(.25, y, .015), rock((.13, .078, .13), 40 + i, 12, .012).move(.30, y, -.095), rock((.12, .074, .09), 50 + i, 12, .012).move(.21, y, -.15)]
    fist.append(rock((.2, .1, .11), 60, 12, .014).rot(yaw=-35).move(.15, -.2, -.07))
    for q in fist:
        m.add(q.xf(R, h).mat(BASALT).bone('hand_l'), tag='fist')
    m.add(ball((.13, .15, .1), 8, 6).move(.16, 0, -.03).xf(R, h).mat(LAVA).bone('hand_l'), tag='fist')
    m.add(lathe([(.17, 0), (.225, .02), (.235, .1), (.225, .18), (.17, .2)], 12, sq=2.8).place(h - d * .27, (1, 0, .3), d).mat(IRON).bone('forearm_l'), tag='fist')
    k = lathe([(.0, 0), (.022, .0), (.0, .06)], 5)
    for a in np.arange(6) * 60:
        m.add(k.copy().scale(1.6).rot(pitch=90).move(.225, 0, .1).rot(yaw=a).place(h - d * .27, (1, 0, .3), d).mat(IRON).bone('forearm_l'), tag='fist')
    # toes
    for sd in 'lr':
        for i in range(3):
            q = rock((.2, .135, .13), 70 + i, 12, .016).move(J['foot_' + sd][0] + .33, J['foot_' + sd][1] + (i - 1) * .13, .066)
            q.V[:, 2] = np.maximum(q.V[:, 2], 0)
            m.add(q.mat(BASALT).bone('toe_' + sd), tag='feet')
    # head: small horned helm, burning visor
    H = J['head']
    s = Sculpt(.03)
    s.ell(H + [.07, 0, .15], (.185, .155, .18), 'head', 0)
    s.ell(H + [.16, 0, .20], (.12, .15, .05), 'head', 0, .02)
    s.box(H + [.15, 0, .0], (.11, .12, .09), .04, 'head', 0, .04)
    s.box(H + [.27, 0, .135], (.09, .13, .026), .01, 'head', 0, .012, op='-')
    s.box(H + [.28, 0, .03], (.06, .016, .09), .008, 'head', 0, .012, op='-')
    helm = s.mesh([IRON], 760, .013, sharp=50)
    m.add(helm, tag='head')
    m.add(ball((.12, .125, .1), 10, 6).move(*(H + [.115, 0, .11])).mat(HOT).tint('#ff5a0c', .3).bone('head'), tag='head')
    m.add(tube([H + [-.1, 0, .16], H + [.02, 0, .335], H + [.17, 0, .315], H + [.27, 0, .19]], [(.02, .015), (.03, .03), (.03, .03), (.018, .012)], 6, 8, sect=4).mat(RUST).bone('head'), tag='head')
    for sg in (1, -1):
        pts = [H + A(p) * [1, sg, 1] for p in ((.05, .12, .2), (.04, .24, .22), (.07, .32, .3), (.15, .345, .40))]
        m.add(tube(pts, [.058, .05, .034, .006], 7, 8, caps='op').mat(Mat('#a89478', .55, .1, wear=.6, wearcol='#e8d9b8')).grad('#2c2420', pts[3], pts[1], .8).bone('head'), tag='head')
        m.add(ring(.06, .014, 10, 4, axis='y').move(*(H + A([.05, sg * .165, .205]))).mat(DARK).bone('head'), tag='head')
    # jaw slab
    m.add(rock((.22, .3, .16), 91, 14, .02).move(*(H + [.06, 0, -.06])).mat(BASALT).bone('head'), tag='head')
    # belt, war banner front and back in team colour
    m.add(ring(.41, (.035, .055), 20, 6, sect=4).scale(.95, 1.02, 1).move(-.03, 0, 1.05).mat(RUST).bone('hips'), tag='belt')
    m.add(prism([(-.13, -.1), (.13, -.1), (.17, .03), (0, .13), (-.17, .03)], .06, .014, dome=.02).rot(yaw=90).move(.37, 0, 1.05).mat(IRON).bone('hips'), tag='belt')
    m.add(ball((.03, .055, .055), 8, 5).move(.405, 0, 1.05).mat(HOT).bone('hips'), tag='belt')
    bn = [c for c in r.chains if c['names'][0] == 'banner0'][0]
    rows = [[(-.43, .24, 1.04), (-.47, 0, 1.03), (-.43, -.24, 1.04)], [(-.51, .25, .76), (-.56, 0, .76), (-.51, -.25, .76)], [(-.55, .24, .5), (-.6, 0, .48), (-.55, -.24, .5)], [(-.56, .21, .30), (-.61, 0, .17), (-.56, -.21, .27)]]
    ban = sheet(rows, 9, 10, .02, fold=lambda u, v: .02 * v * np.sin(u * 17), drop=lambda u, v: v > .88 and int(u * 8) in (2, 5)).mat(CLOTH)
    ban.tint('#e0b060', lambda V, u: (np.abs(u[:, 0] - .5) > .43) * 1., team=0)
    m.add(ban.chain(bn['names'], lambda V, u: u[:, 1]), tag='banner')
    GOLD = Mat('#c9974a', .45, .7, wear=.6, wearcol='#ffe2a0')
    for k, o in enumerate(([(-.15, -.09), (0, .16), (.15, -.09), (.085, -.09), (0, .055), (-.085, -.09)], [(-.045, -.09), (0, -.01), (.045, -.09)], [(-.15, -.15), (.15, -.15), (.13, -.12), (-.13, -.12)])):
        e = prism(o, .02, .005).rot(yaw=90).move(-.588, 0, .66)
        m.add(e.mat(GOLD).chain(bn['names'], lambda V, u: (1.04 - V[:, 2]) / .8), tag='banner')
    m.add(sheet([[(.40, -.15, 1.0), (.43, 0, 1.0), (.40, .15, 1.0)], [(.42, -.15, .75), (.47, 0, .74), (.42, .15, .75)], [(.40, -.12, .55), (.45, 0, .46), (.40, .12, .55)]], 5, 6, .02).mat(CLOTH).blend('hips', 'thigh_l', .25).mixw('thigh_r', .25), tag='banner')
    for p in ram(r):
        m.add(p, tag='ram')
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(.0, 0, -.06), sp=(8, 6, 0), hd=(0, 0, 0), hf=.1, R=(.42, .42, -.72), Rp=(-.8, 1, -.2), L=(.32, .5, -.72), Lp=(-.7, 1, 0), fr=(-.12, .02, 0, 0, 16), fl=(.12, .02, 0, 0, 16), cr=2, cl=2)


def clips(r):
    S = stance()
    r.extra = lambda clip, t, u, p: {'ram': (r.ramd * (float(p['a1'][0]) * .42), np.eye(3))}
    r.knee_out = .35
    L = library(r, S, idle_T=3.0, breathe=1.5, death='front')

    def arms(u, c, s, b):
        return dict(R=(.38 + .2 * -c, .40, -.70 + .06 * b), Rp=(-.8, 1, -.2), L=(.30 + .62 * c, .42, -.70 + .22 * max(c, 0)), Lp=(-.7, 1, 0))
    L['death'] = Clip(1.2, [(0, 'S'), (.12, dict(hips=(-.1, 0, -.08), hr=(4, -12, 6), sp=(10, -22, 8), hd=(0, -20, 0), R=(-.2, .7, -.2), L=(-.1, .8, .1), cr=10, cl=14)),
                            (.42, dict(hips=(.03, 0, -.5), hr=(6, 10, 5), sp=(8, 26, 8), hd=(6, 26, 6), R=(.2, .62, -.7), L=(.35, .4, -.6), fr=(-.42, .1, .02, 58, 10), fl=(-.46, .14, .02, 58, 10), cr=0, cl=0)),
                            (.56, dict(hips=(.05, 0, -.48), sp=(8, 18, 8), hd=(10, 34, 6))),
                            (.84, dict(hips=(.34, .02, -.72), hr=(14, 70, 6), sp=(8, 6, 6), hd=(24, 40, 14), R=(-.12, .95, .30), Rp=(-.6, .2, .8), L=(-.05, .62, .66), Lp=(-.6, .8, .3), fr=(-.62, .16, .06, 75, 14), fl=(-.55, .18, .06, 75, 24))),
                            (.93, dict(hips=(.34, .02, -.69))), (1.03, dict(hips=(.34, .02, -.73))), (1.2, {})], settle=True)
    L['run'] = gait(r, S, duty=.265, reach=1.22, lean=20, bounce=.055, sway=.10, twist=13, chest=17, crouch=.14, lift=.28, width=.0, kick=40, roll=7, arms=arms, head=4)
    # basics: jab, backhand haymaker, two-handed overhead that knocks back
    L['basic_a'] = Clip(.5, [(0, 'S'), (.075, dict(hips=(-.07, .02, -.12), hr=(-16, 0, 0), sp=(-34, 0, 0), R=(-.25, .55, -.35), a1=-.25, L=(.55, .3, -.35))),
                             (.15, dict(hips=(.16, 0, -.15), hr=(22, 8, 0), sp=(44, 12, 0), R=(.99, -.12, -.12), a1=.55, L=(-.1, .6, -.5), fr=(.12, .02, 0, 0, 10), hd=(6, 4, 0))),
                             (.2, dict(R=(1.0, -.16, -.13), a1=1., hips=(.19, 0, -.16), sp=(48, 14, 0))), (.3, dict(a1=.3, sp=(38, 12, 0), R=(.85, .05, -.3))), (.5, 'S')])
    L['basic_b'] = Clip(.52, [(0, dict(sp=(26, 10, 0), R=(.7, .1, -.35))), (.075, dict(hr=(20, 4, 0), sp=(48, 14, -8), R=(.55, -.35, -.05), L=(.5, .55, -.2), hips=(-.02, .03, -.14))),
                              (.16, dict(hr=(-20, 4, 0), sp=(-46, 6, 6), R=(.55, .85, .08), Rp=(-.4, .2, -1), L=(-.1, .7, -.4), hips=(.12, -.05, -.14), a1=.7, fl=(.26, .04, 0, 0, 16))),
                              (.23, dict(sp=(-58, 4, 8), R=(.1, 1.0, .05), a1=.9)), (.34, dict(sp=(-40, 6, 4), a1=.2)), (.52, 'S')])
    L['basic_c'] = Clip(.6, [(0, 'S'), (.1, dict(hips=(-.08, 0, .02), hr=(0, -10, 0), sp=(0, -26, 0), R=(.12, .28, .95), L=(.12, .28, .9), Rp=(-.2, 1, .2), Lp=(-.2, 1, .2), cr=16, cl=16, hd=(0, -14, 0), fr=(-.1, .02, 0, 24, 16))),
                             (.19, dict(hips=(.16, 0, -.3), hr=(0, 24, 0), sp=(0, 44, 0), R=(.78, .02, -.35), L=(.78, .05, -.42), a1=1., cr=0, cl=0, hd=(0, 10, 0), fr=(.14, .06, 0, 0, 16))),
                             (.25, dict(hips=(.17, 0, -.34), sp=(0, 50, 0), R=(.72, .02, -.5), L=(.72, .05, -.55))), (.38, dict(a1=.2, hips=(.15, 0, -.29), sp=(0, 44, 0))), (.6, 'S')])
    slam = dict(hips=(.10, 0, -.42), hr=(8, 26, 0), sp=(10, 46, 0), R=(.62, .16, -.66), hd=(0, 4, 0), a1=1., cr=0, cl=0)
    L['cast_1'] = Clip(.75, [(0, 'S'), (.17, dict(hips=(-.08, 0, .0), hr=(-14, -8, 0), sp=(-26, -20, 0), R=(-.05, .45, .85), Rp=(-.6, .8, .2), L=(.75, .25, -.05), cr=16, fr=(-.2, .04, 0, 18, 16))),
                             (.29, dict(L=(-.2, .7, -.4), **slam)), (.36, dict(sp=(12, 52, 0), hips=(.1, 0, -.46))), (.52, dict(a1=.6)), (.75, 'S')])
    L['cast_2'] = Clip(.7, [(0, 'S'), (.17, dict(hips=(0, 0, -.38), hr=(0, 20, 0), sp=(0, 44, 0), R=(.35, .25, -.9), L=(.35, .25, -.95), hd=(0, 0, 0))),
                            (.34, dict(hips=(.03, 0, .02), hr=(0, -6, 0), sp=(0, -22, 0), R=(.62, .55, .6), L=(.62, .5, .62), Rp=(-.4, 1, 0), Lp=(-.4, 1, 0), cr=18, cl=18, hd=(0, -10, 0))),
                            (.48, dict(R=(.66, .55, .5), L=(.66, .5, .52))), (.7, 'S')])
    L['cast_3'] = Clip(.6, [(0, 'S'), (.1, dict(hips=(-.12, 0, -.2), sp=(-14, 24, 0), hr=(0, 10, 0))),
                            (.22, dict(hips=(.2, 0, -.24), hr=(-26, 34, 0), sp=(-26, 26, 0), hd=(0, 4, 0), R=(.55, .1, -.55), a1=.0, L=(-.55, .5, -.3), fr=(.5, .04, .06, 0, 10), fl=(-.6, .04, .02, 55, 10))),
                            (.42, dict(R=(.62, .08, -.5), fr=(.42, .04, .0, 0, 10))), (.6, dict(_='S', hips=(0, 0, -.12), sp=(0, 14, 0)))], wind=lambda t: (-9, 0, .5) if t > .1 else (0, 0, 0))
    L['dash'] = L['cast_3']
    L['ult'] = Clip(1.3, [(0, 'S'), (.2, dict(hips=(-.04, 0, -.45), hr=(0, 24, 0), sp=(0, 40, 0), R=(-.3, .5, -.7), L=(-.35, .5, -.7), hd=(0, -10, 0))),
                          (.42, dict(hips=(.06, 0, .28), hr=(0, -16, 0), sp=(-10, -30, 0), R=(-.05, .3, .98), L=(.0, .3, .95), Rp=(-.2, 1, .2), Lp=(-.2, 1, .2), cr=20, cl=20, fr=(-.35, .06, .4, 60, 10), fl=(.15, .06, .5, 40, 10), hd=(0, -6, 0))),
                          (.62, dict(hips=(.08, 0, .3), sp=(-14, -36, 0))),
                          (.76, dict(L=(.6, .3, -.62), fr=(-.35, .1, 0, 40, 10), fl=(.35, .1, 0, 0, 10), **{**slam, 'hips': (.12, 0, -.46)})),
                          (.84, dict(hips=(.12, 0, -.52), sp=(10, 56, 0))), (1.05, dict(a1=.7)), (1.3, 'S')], wind=lambda t: (0, 0, -6) if t < .6 else (0, 0, 9 if t < .78 else 0))
    L['victory'] = Clip(1.7, [(0, 'S'), (.25, dict(hips=(0, 0, -.2), sp=(0, 26, 0), hd=(0, 16, 0), R=(.4, .3, -.8), L=(.4, .3, -.8))),
                              (.55, dict(hips=(0, 0, .0), hr=(0, -8, 0), sp=(0, -26, 0), hd=(0, -26, 0), R=(.1, .75, .75), L=(.1, .75, .72), Rp=(-.2, .6, -.6), Lp=(-.2, .6, -.6), cr=16, cl=16, a1=1.)),
                              (.8, dict(R=(.12, .7, .8), L=(.12, .7, .78), sp=(0, -28, 0))), (1.05, dict(a1=.2, R=(.1, .75, .7), L=(.1, .75, .7))), (1.7, {})])
    return L
