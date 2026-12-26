"""ODESSA QUILL, the Long Verdict. Primary shape: a tall stroke crossed by a longer one, under a wide disc of a hat.
Secondary: flared coat, sweeping plume. Tertiary: star chart on the coat back, monocle, telescope rifle."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

COAT = Mat('#1c2c5e', .72, 0, wear=.35, wearcol='#6076b8', var=.10)
COAT2 = Mat('#131d42', .75, 0, wear=.3, wearcol='#4a5c98', var=.08)
CREAM = Mat('#e6d8b8', .75, 0, wear=.2, var=.05, cav=.6)
BRASS = Mat('#c8963f', .30, .9, wear=.6, wearcol='#fff0b8', var=.08, cav=.7)
GUN = Mat('#2b3350', .35, .8, wear=.8, wearcol='#97a5d6', var=.06)
WOOD = Mat('#5a2f1c', .45, 0, wear=.4, wearcol='#a8693f', var=.18, vfreq=12)
CYAN = Mat('#39d8ff', .3, 0, emis=.5, wear=0, cav=0, var=0)
SKIN = Mat('#bd8058', .55, 0, wear=0, cav=.35, var=.03)
LIP = Mat('#8a3a35', .4, 0, wear=0, var=0)
HAIR = Mat('#2a1512', .5, 0, wear=.4, wearcol='#7a4632', var=.15)
BOOT = Mat('#2a1c18', .42, 0, wear=.6, wearcol='#8a6248', var=.1)
TEAM = Mat('#4a5fa8', .75, 0, team=.95, wear=.25)


def rig():
    J = dict(hips=(0, 0, .955), spine=(0, 0, 1.06), chest=(.0, 0, 1.19), neck=(-.005, 0, 1.425), head=(.005, 0, 1.49), top=(.0, 0, 1.735),
             clav=(0, .04, 1.375), upperarm=(-.005, .175, 1.375), forearm=(-.025, .345, 1.155), hand=(.02, .47, .955), fingers=(.035, .51, .875),
             fingers_r=(.11, -.47, .955),
             thigh=(0, .088, .93), shin=(.018, .10, .505), foot=(-.015, .105, .09), toe=(.11, .112, .022), tiptoe=(.18, .115, .016))
    r = Rig(1.75, J)
    r.pauldrons(.4)
    for n, y, x, w in (('bl', .10, -.12, 0), ('br', -.10, -.12, 2.), ('sl', .17, .01, 1.), ('sr', -.17, .01, 3.)):
        k = .85 if x < 0 else .5
        r.chain(n, 'hips', [(x, y, 1.0), (x * 1.5 - .02, y * 1.35, .70), (x * 2.0 - .06, y * 1.7, .33)], stiff=.05, damp=.1, wind=k, radius=.035, phase=w)
    r.chain('plume', 'head', [(-.06, .10, 1.72), (-.22, .16, 1.83), (-.40, .20, 1.78), (-.55, .21, 1.60)], stiff=.16, damp=.10, grav=.3, wind=.6, sway=3, cols=False)
    r.chain('braid', 'head', [(-.10, 0, 1.56), (-.155, .0, 1.40), (-.17, .0, 1.27), (-.165, .0, 1.14)], stiff=.05, damp=.08, radius=.035)
    r.chain('cape', 'chest', [(-.10, .15, 1.40), (-.16, .22, 1.20), (-.20, .26, .98)], stiff=.05, damp=.1, radius=.04, phase=1.)
    r.caps = [('thigh_l', 'shin_l', .085), ('thigh_r', 'shin_r', .085), ('shin_l', 'foot_l', .06), ('shin_r', 'foot_r', .06), ('hips', 'chest', .125)]
    return r


def rifle():
    """Grip at the origin, barrel +X, up +Z. 2.15 m from butt to prongs."""
    P = []
    P.append(tube([(-.012, 0, .04), (0, 0, -.02), (-.02, 0, -.085)], [(.017, .024), (.016, .021), (.018, .025)], 7, 5, up=(1, 0, 0)).mat(WOOD))
    P.append(tube([(-.10, 0, .065), (.02, 0, .072), (.20, 0, .07), (.33, 0, .06)], [(.024, .034), (.030, .042), (.028, .040), (.018, .026)], 8, 7, sect=4).mat(GUN))
    # stock: skeleton butt in walnut and brass
    P.append(tube([(-.08, 0, .07), (-.22, 0, .045), (-.38, 0, .015), (-.50, 0, .0)], [(.02, .026), (.020, .030), (.022, .052), (.022, .072)], 8, 7, sect=2.6, caps='of').mat(WOOD))
    P.append(tube([(-.497, 0, .0), (-.522, 0, .0)], [(.026, .080), (.024, .076)], 8, 2, sect=3, caps='ff').mat(BRASS))
    P.append(tube([(-.05, 0, .025), (.02, 0, -.028), (.075, 0, -.012), (.085, 0, .03)], .0055, 4, 7).mat(BRASS))
    # twin rails with the field between them
    for z, s in ((.110, 1), (.022, -1)):
        q = tube([(.18, 0, z), (.5, 0, z), (1.25, 0, z - s * .010), (1.52, 0, z - s * .004), (1.64, 0, z + s * .014)], [(.013, .017), (.012, .016), (.009, .013), (.009, .015), (.002, .003)], 4, 7, sect=[(-1, -1), (1, -1), (1, .5), (.4, 1), (-.4, 1), (-1, .5)] if s > 0 else [(1, 1), (-1, 1), (-1, -.5), (-.4, -1), (.4, -1), (1, -.5)], caps='fp').mat(GUN)
        P.append(q)
    P.append(tube([(.25, 0, .066), (1.50, 0, .066)], [.009, .0055], 5, 2, caps='pp').mat(CYAN))
    for x, R in ((.34, .070), (.62, .058), (.92, .053), (1.22, .049), (1.47, .050)):
        P.append(ring(R, (.007, .013), 12, 4, axis='x', sect=5).move(x, 0, .066).mat(BRASS))
    # astrolabe receiver
    P.append(ring(.092, .008, 18, 5, axis='y').move(.12, 0, .075).mat(BRASS))
    P.append(ring(.074, .006, 16, 5, axis='y').rot(pitch=0, roll=32).move(.12, 0, .075).mat(BRASS))
    P.append(ball(.030, 9, 7).move(.12, 0, .075).scale(1, 1.5, 1, at=(.12, 0, .075)).mat(CYAN))
    # telescope
    P.append(lathe([(0, -.16), (.018, -.165), (.021, -.15), (.017, -.13), (.017, -.02), (.024, -.015), (.024, .10), (.030, .11), (.030, .25), (.035, .26), (.035, .29), (.026, .29), (0, .28)], 10, axis='x').move(.06, 0, .178).mat(BRASS).tint('#39d8ff', lambda V, u: (V[:, 0] > .335) * (np.hypot(V[:, 1], V[:, 2] - .178) < .02), emis=.4, metal=0))
    for x in (.02, .24):
        P.append(box(.022, .014, .055, .003).move(x, 0, .13).mat(GUN))
    # forestock
    P.append(tube([(.34, 0, .012), (.5, 0, .0), (.72, 0, .012)], [(.012, .010), (.020, .018), (.010, .009)], 7, 5).mat(WOOD))
    # pennant and trigger-hand charm in team colour
    P.append(ribbon([(.80, .0, .015), (.79, 0, -.09), (.77, 0, -.21)], [.030, .032, .002], side=(1, 0, 0), nu=3, nv=5, thick=.006).mat(TEAM))
    return P


def hat(r):
    H = r.J['head']
    n = 26
    a = np.arange(n) * TAU / n
    rows = []
    c = H + [-.012, 0, .175]
    for f, dz in ((1., .012), (1.55, .004), (2.4, .004), (3.05, .016)):
        rx, ry = .098 * f * 1.02, .086 * f * 1.08
        # right side of the brim is pinned up, front dips
        lift = smooth(-.2, -1., np.sin(a)) * (f - 1) ** 1.3 * .075 - .018 * (f - 1) * np.cos(a) + .010 * (f - 1) * np.sin(2 * a)
        rows.append(np.stack([c[0] + rx * np.cos(a), ry * np.sin(a) * (1 - .10 * smooth(-.2, -1., np.sin(a)) * (f - 1) / 2), c[2] + dz + lift], 1))
    brim = sheet(rows, n, 7, .012, closed=True, sharp=60).mat(COAT2)
    up = brim.V[:, 2]
    P = [brim]
    edge = resample(np.array(rows[-1]), 40, closed=True)
    P.append(tube(np.vstack([edge, edge[:2]]), .0065, 4, caps='oo').mat(BRASS))
    crown = lathe([(.108, 0), (.105, .03), (.098, .075), (.101, .108), (.090, .122), (.04, .112), (0, .108)], 16, sharp=60).scale(1.02, .92, 1)
    crown.V[:, 2] += .018 * (crown.V[:, 0] / .1) * (crown.V[:, 2] > .05) * -1
    P.append(crown.move(c[0], 0, c[2] + .008).mat(COAT2))
    P.append(band((c[0], 0, c[2] + .034), (.106, .097), .034, .007, 18).mat(TEAM))
    P.append(ring(.024, .006, 10, 5, axis='y').move(c[0] - .01, .103, c[2] + .040).mat(BRASS))
    P.append(ball((.014, .008, .014), 7, 5).move(c[0] - .01, .103, c[2] + .040).mat(CYAN))
    for p in P:
        p.rot(pitch=3, roll=-5, at=c).bone('head')
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    s = Sculpt(.03)
    body(r, s, 0, limb=.90, torso=.92, waist=.74, bust=.72, hips=1.04, shoulder=.98, m_leg=1)
    b = s.mesh([COAT, CREAM], 2100, .0135)
    b.tint('#2a1c18', lambda V, u: smooth(.55, .53, V[:, 2]), rough=.42)
    b.tint('#a9714e', lambda V, u: smooth(1.42, 1.435, V[:, 2]) * (np.abs(V[:, 1]) < .09))
    # waistcoat and shirt front
    b.tint('#e6d8b8', lambda V, u: smooth(.055, .085, V[:, 0]) * smooth(.07, .05, np.abs(V[:, 1])) * (V[:, 2] > 1.0) * (V[:, 2] < 1.40))
    m.add(b, tag='body')
    for p in face(r, SKIN, LIP, HAIR, '#7a5a2a', 1500, tilt=.004):
        m.add(p, tag='face')
    # hair: side sweep and a braid down the back
    s = Sculpt(.02)
    s.ell(H + [-.028, 0, .135], (.098, .086, .098), 'head', 0)
    s.both('path', [H + [.055, .066, .19], H + [.035, .086, .12], H + [-.02, .082, .05]], [.022, .024, .012], 'head', 0, .015)
    s.ell(H + [.105, 0, .12], (.085, .066, .085), 'head', 0, .015, op='-')
    m.add(s.mesh([HAIR], 520, .012), tag='hair')
    br = [c for c in r.chains if c['names'][0] == 'braid0'][0]
    pts = resample(br['pts'], 15)
    rad = np.linspace(.034, .016, 15) * (1 + .28 * np.cos(np.arange(15) * math.pi))
    m.add(tube(pts, np.stack([rad * 1.15, rad], 1), 7, 15, caps='rp').mat(HAIR).chain(br['names'], lambda V, u: u[:, 1]), tag='hair')
    m.add(band(pts[-3], (.02, .018), .03, .006, 8).mat(BRASS).bone('braid2'), tag='hair')
    for p in hat(r):
        m.add(p, tag='hat')
    # plume: a real ostrich curve made of overlapping barbs
    pc = [c for c in r.chains if c['names'][0] == 'plume0'][0]['pts']
    pn = ['plume0', 'plume1', 'plume2']
    sp = resample(pc, 13)
    m.add(tube(sp, np.linspace(.007, .002, 13), 4, caps='op').mat(CREAM).chain(pn, lambda V, u: u[:, 1]), tag='plume')
    T = norm(np.gradient(sp, axis=0))
    for i in range(1, 13):
        v = i / 12
        L = .125 * math.sin(math.pi * (v * .80 + .16)) ** .7
        for sg in (1, -1):
            d = norm(T[i] * .75 + np.array([0, sg * 1., -.05]))
            q = leaf(L * 1.1, .040, .030, .005, 3, 4).place(sp[i] - T[i] * .02, d, (0, -sg * .25, 1)).mat(CREAM)
            q.tint('#39d8ff', lambda V, u: smooth(.55, 1., v * .6 + u[:, 1] * .4) * .85, emis=.10)
            m.add(q.chain(pn, np.full(len(q.V), v)), tag='plume')
    # monocle visor over the right eye, arm running back under the hat
    e = H + [.092, -.0325, .128]
    m.add(ring(.027, .0055, 14, 5, axis='x').rot(yaw=-14).move(*e).mat(BRASS).bone('head'), tag='monocle')
    m.add(lathe([(0, .009), (.014, .007), (.025, 0)], 12, axis='x').rot(yaw=-14).move(*e).mat(CYAN).bone('head'), tag='monocle')
    m.add(tube([e + [-.004, -.024, .008], e + [-.05, -.052, .012], e + [-.10, -.058, .010]], (.004, .009), 5, 5).mat(BRASS).bone('head'), tag='monocle')
    # high collar, lapels
    col = skirt([(1.505, -.015, .098, .104), (1.45, -.01, .078, .080), (1.40, -.005, .088, .10)], 18, 4, gap=95, folds=0, thick=.012).mat(COAT)
    m.add(col.tint('#c8963f', lambda V, u: smooth(.2, .02, u[:, 1])).bone('chest'), tag='coat')
    for sg in (1, -1):
        L = ribbon([(.075, sg * .055, 1.425), (.118, sg * .070, 1.33), (.140, sg * .050, 1.20), (.108, sg * .035, 1.06)], [.026, .040, .032, .010], side=(-.35 * sg, 1, 0), nu=3, nv=6, thick=.010).mat(COAT2)
        m.add(L.skin(r, ['chest', 'spine']), tag='coat')
    # cravat
    m.add(ribbon([(.072, 0, 1.45), (.105, 0, 1.40), (.125, 0, 1.33)], [.022, .036, .018], nu=4, nv=5, thick=.016, wave=.01).mat(CREAM).bone('chest'), tag='coat')
    m.add(ball((.010, .013, .013), 7, 5).move(.108, 0, 1.415).mat(CYAN).bone('chest'), tag='coat')
    # coat skirts
    ch = [n for c in r.chains if c['names'][0][:2] in ('bl', 'br', 'sl', 'sr') for n in c['names']]
    sk = skirt([(1.085, 0, .074, .092), (1.00, -.01, .118, .146), (.80, -.035, .175, .215), (.55, -.07, .235, .275), (.27, -.12, .305, .345)], 30, 9, gap=58, folds=5, fold=.040, thick=.012, phase=.7, power=1.1, trim=(.028, .05),
               hem=lambda a: .10 * smooth(.32, 0, np.minimum(a, 1 - a)) - .02 * np.cos(a * TAU * 2)).mat(COAT)
    inner = np.linalg.norm(sk.V[:, :2] - [-.06, 0], axis=1)
    k = len(sk.V) // 2
    side = np.zeros(len(sk.V))
    side[sk.inner] = 1
    sk.tint('#e6d8b8', side)
    sk.border('#c8963f', .028, .05, metal=.5, rough=.4).tint('#e6d8b8', side)
    # deeper blue down in the pleats
    sk.tint('#0f1736', lambda V, u: (1 - side) * (u[:, 1] < .949) * smooth(.2, -1., np.sin(5 * TAU * u[:, 0] + .7)) * smooth(.1, .6, u[:, 1]) * .8)
    sk.skin(r, ch + ['hips'], 3)
    sk.mixw('hips', lambda V, u: smooth(.16, .0, u[:, 1]))
    m.add(sk, tag='coat')
    # star chart on the back: brass threads, cyan stars. Offsets are laid on the coat by projection.
    stars = [(-.02, .92), (-.10, .82), (.05, .78), (-.03, .67), (.13, .66), (-.15, .58), (.03, .52), (.16, .47)]
    link = ((0, 1), (0, 2), (1, 3), (2, 3), (2, 4), (3, 5), (3, 6), (4, 6), (6, 7))
    P0 = on_surface(sk, [(0, y, z) for y, z in stars], lift=.007)
    for i, j in link:
        q = on_surface(sk, [(0, stars[i][0] * (1 - t) + stars[j][0] * t, stars[i][1] * (1 - t) + stars[j][1] * t) for t in (0, .33, .67, 1)], lift=.005)
        m.add(tube(q, .0035, 3, 4, caps='oo').mat(BRASS).inherit(sk), tag='stars')
    for i, q in enumerate(P0):
        m.add(hull([(0, .016, 0), (0, -.016, 0), (0, 0, .022), (0, 0, -.022), (-.010, 0, 0), (.004, 0, 0)], 0).scale(1.7 if i in (0, 3, 7) else 1.1).move(*q).mat(CYAN).inherit(sk), tag='stars')
    # half-cape on the left shoulder in team colour
    cp = ribbon([(-.050, .150, 1.450), (-.105, .19, 1.36), (-.150, .215, 1.16), (-.185, .235, .90)], [.075, .120, .135, .150], side=(-.55, .83, 0), nu=10, nv=8, thick=.011, curl=.22, seed=2, folds=(2.5, .016), trim=(.05, .05)).mat(TEAM)
    cp.border('#c8963f', .05, .05, team=0, metal=.5, rough=.4)
    m.add(cp.skin(r, ['chest', 'cape0', 'cape1'], 3).mixw('pauld_l', lambda V, u: smooth(.35, .0, u[:, 1]) * .7), tag='cape')
    m.add(tube([(.085, .055, 1.40), (.05, .13, 1.435), (-.03, .19, 1.445), (-.10, .15, 1.425)], .011, 5, 7).mat(BRASS).blend('chest', 'pauld_l', .35), tag='cape')
    for i, sd in enumerate('lr'):
        U = J['upperarm_' + sd]
        sg = 1 if sd == 'l' else -1
        ep = lathe([(.074, -.012), (.078, 0), (.062, .022), (.03, .034), (0, .037)], 12).scale(1, 1.05, 1).rot(roll=-sg * 30).move(*(U + [0, sg * .018, .040])).mat(BRASS)
        m.add(ep.bone('pauld_' + sd), tag='trim')
    # cuffs, belts, buttons
    e_, w = J['forearm_l'], J['hand_l']
    d = norm(w - e_)
    m.add(lathe([(.033, .0), (.050, .015), (.057, .095), (.050, .10), (.036, .06)], 12).place(w - d * .115, (1, 0, 0), d).mat(COAT).tint('#c8963f', lambda V, u: (((V - (w - d * .115)) @ d) > .085) * 1., metal=.5, rough=.4).bone('forearm_l'), both=True, tag='trim')
    m.add(lathe([(.028, .0), (.040, .01), (.030, .045), (.026, .05)], 10).place(w - d * .025, (1, 0, 0), d).mat(CREAM).bone('forearm_l'), both=True, tag='trim')
    m.add(band((.0, 0, 1.075), (.078, .096), .045, .011, 18).mat(BOOT).bone('spine'), tag='trim')
    m.add(box(.016, .055, .055, .006).move(.092, 0, 1.075).mat(BRASS).bone('spine'), tag='trim')
    for i in range(3):
        for sg in (1, -1):
            m.add(lathe([(.009, 0), (.008, .005), (0, .007)], 6, axis='x').move(*(A([.125 - i * .008, sg * .030, 1.26 - i * .06]))).mat(BRASS).skin(r, ['chest', 'spine']), tag='trim')
    m.add(tube([(.09, .11, 1.02), (.04, .155, .965), (-.06, .15, .94), (-.12, .05, .955)], (.007, .014), 4, 7, sect=5).mat(BOOT).bone('hips'), tag='trim')
    m.add(lathe([(0, -.075), (.028, -.075), (.028, .06), (.032, .062), (.032, .078), (0, .078)], 9).rot(pitch=20).move(.02, .185, .90).mat(BOOT).tint('#c8963f', lambda V, u: smooth(.955, .965, V[:, 2]), metal=.6).bone('hips'), tag='trim')
    # boots: turned-down tops, heel, brass toe
    k_, f = J['shin_l'], J['foot_l']
    m.add(lathe([(.050, .0), (.066, .01), (.078, .085), (.066, .09), (.055, .05)], 12).place(k_ + (f - k_) * .06 + [0, 0, -.02], (1, 0, 0), (0, 0, 1)).mat(BOOT).tint('#e6d8b8', lambda V, u: smooth(k_[2] + .015, k_[2] + .03, V[:, 2])).bone('shin_l'), both=True, tag='boots')
    m.add(box(.045, .045, .055, .008, taper=(1.15, 1.1)).move(f[0] - .035, f[1], .0275).mat(BOOT).bone('foot_l'), both=True, tag='boots')
    m.add(tube([J['toe_l'] + [-.02, 0, .012], J['tiptoe_l'] + [-.01, 0, .012], J['tiptoe_l'] + [.025, 0, .010]], [(.040, .028), (.032, .024), (.008, .008)], 8, 4, caps='op').mat(BRASS).bone('toe_l'), both=True, tag='boots')
    for sd in 'lr':
        m.add(put_hand(r, sd, .88, 'grip').mat(BOOT), tag='hands')
    W = rifle()
    at = held(r, 'r', W, .88, gun=True)
    for p in W:
        m.add(p, tag='rifle')
    second_grip(r, (.50, 0, -.030), fingers=(.15, 1, .25), thumb=(1, 0, 0), scale=.88, gun=True)
    # palm up under the forestock
    r.add('muzzle', 'hand_r', at((1.68, 0, .066)))
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(0, 0, -.045), hr=(-24, 0, 0), sp=(8, -2, 0), hd=(0, 0, 0), hf=.1, R=(.20, .16, -.66), Rd=(.50, -.52, .70), Ru=(-.75, .10, .65), Rp=(-.9, .7, -.3),
                Lw=1, L=(.4, 0, -.4), Lp=(-.2, 1, -.6), fr=(-.20, .06, 0, 0, 34), fl=(.13, .03, 0, 0, 4), cr=0, cl=2)


AIM = dict(R=(.30, .06, -.16), Rd=(1, .0, .0), Ru=(0, 0, 1), Rs=1., Rp=(-.5, 1, -.35), hr=(-38, 0, 0), sp=(-4, 2, 4), hd=(0, 4, 8), hf=0.)


def clips(r):
    S = stance()
    r.knee_out = .15
    L = library(r, S, idle_T=2.8, breathe=.8, idle=lambda u, s, c: dict(Rd=(.02 * s, 0, .02 * c), hips=(0, .012 * c, 0)))

    def arms(u, c, s, b):
        return dict(R=(.18 - .05 * c, .20, -.60 + .035 * b), Rd=(.42 + .06 * c, -.62, .68), Ru=(-.75, .10, .65), Rp=(-.9, .7, -.3), Lw=1, Lp=(-.2, 1, -.6))
    L['run'] = gait(r, S, duty=.27, reach=1.24, lean=13, bounce=.045, sway=.02, twist=10, chest=13, crouch=.09, lift=.30, arms=arms, kick=66)
    A0 = {**AIM, 'fr': (-.24, .06, 0, 0, 34), 'fl': (.17, .03, 0, 0, 4)}
    L['basic_a'] = Clip(.58, [(0, 'S'), (.085, dict(hips=(-.03, 0, -.08), **A0)), (.13, dict(hips=(-.01, 0, -.085))),
                              (.165, dict(R=(.14, .06, -.10), Rd=(.985, .0, .17), hips=(-.07, 0, -.08), sp=(-10, -7, 5), cr=9, hd=(0, 1, 9))), (.27, dict(R=(.25, .06, -.14), Rd=(1, 0, .06), sp=(-5, -1, 4), cr=2)),
                              (.36, dict(R=(.30, .06, -.16), Rd=(1, 0, 0), hips=(-.02, 0, -.075))), (.58, 'S')], lag=.006)
    L['basic_b'] = L['basic_a']
    # C: lever-flourish, spun over the wrist after the shot
    L['basic_c'] = Clip(.6, [(0, 'S'), (.085, dict(hips=(-.02, 0, -.12), **A0)), (.13, {}), (.165, dict(R=(.10, .08, -.08), Rd=(.96, 0, .28), hips=(-.08, 0, -.09), sp=(-14, -11, 5), cr=12)),
                             (.30, dict(R=(.34, .20, -.30), Rd=(.55, -.30, .78), sp=(-2, 2, 2))), (.60, 'S')], lag=.006)
    L['cast_1'] = Clip(.75, [(0, 'S'), (.12, dict(hips=(0, 0, -.34), fr=(-.46, .06, .0, 48, 10), fl=(.30, .05, 0, 0, 4), **AIM)), (.27, dict(hips=(.01, 0, -.35), sp=(-2, 6, 5))),
                             (.31, dict(R=(.02, .10, -.06), Rd=(.94, 0, .34), hips=(-.13, 0, -.30), sp=(-14, -16, 6), cr=16, hd=(0, -6, 10))), (.46, dict(R=(.22, .07, -.13), Rd=(1, 0, .08), sp=(-5, 0, 4), cr=3)), (.75, 'S')], lag=.006)
    # gravity snare: left hand lets go and lobs underhand
    L['cast_2'] = Clip(.6, [(0, 'S'), (.13, dict(hr=(16, 4, 0), sp=(26, 10, 0), Lw=0, L=(-.55, .25, -.70), Ld=(.3, 0, 1), Lu=(-.6, 0, -.8), R=(.15, .32, -.6), Rd=(.2, .1, .98), Ru=(-1, 0, .2), hips=(-.03, 0, -.12))),
                            (.25, dict(hr=(-26, 4, 0), sp=(-20, 6, 0), L=(.86, .02, .18), Ld=(-.2, -.3, .9), Lu=(.9, 0, .45), hips=(.10, 0, -.09))), (.33, dict(L=(.80, .0, .34))), (.6, 'S')])
    # recoil vault: fires at her own feet and flies backwards
    L['cast_3'] = Clip(.65, [(0, 'S'), (.09, dict(R=(.42, .10, -.34), Rd=(.55, 0, -.83), Ru=(.83, 0, .55), Rs=1., hips=(.02, 0, -.26), sp=(-8, 24, 0), hd=(0, 14, 0))),
                             (.15, dict(R=(.25, .14, -.12), Rd=(.66, 0, -.75), hips=(-.08, 0, .10), hr=(-24, -20, 0), sp=(-6, -6, 0), fr=(.10, .05, .25, 20, 10), fl=(.34, .05, .36, 10, 5), hd=(0, 6, 0))),
                             (.36, dict(hr=(-24, -26, 0), sp=(-4, 14, 0), fr=(.22, .05, .46, 24, 10), fl=(.42, .05, .30, 6, 5))), (.65, dict(hr=(-24, -4, 0), sp=(4, 8, 0), Rd=(.8, -.2, .1), Ru=(0, 0, 1), R=(.3, .12, -.4), fr=(-.12, .06, .14, 30, 20), fl=(.12, .04, .12, 20, 5)))], wind=lambda t: (9, 0, -2) if t > .14 else (0, 0, 0), clamp=False)
    # heavenfall: rifle raised to the sky, off hand draws the verdict down
    L['ult'] = Clip(1.2, [(0, 'S'), (.18, dict(hips=(0, 0, -.16), sp=(4, 16, 0), hd=(0, 10, 0))), (.40, dict(hips=(0, 0, .0), hr=(-10, 0, 0), sp=(-6, -14, 0), hd=(0, -24, 0), Lw=0, R=(.22, .16, .66), Rd=(.12, 0, 1), Ru=(-1, 0, .12), Rs=1., Rp=(-.2, 1, 0), L=(-.1, .45, .1), Ld=(0, .2, 1), Lu=(.2, .8, .2), cr=14)),
                          (.52, dict(R=(.22, .16, .72))), (.56, dict(R=(.20, .16, .54), sp=(-6, -8, 0), hips=(0, 0, -.07))), (.72, dict(R=(.22, .16, .64), L=(.30, .35, .75), Lu=(.2, .1, 1), Ld=(-1, 0, .2), hd=(0, -16, 0))),
                          (.90, dict(L=(.92, .08, -.05), Lu=(1, 0, -.1), Ld=(0, -.2, 1), sp=(-14, 8, 0), hips=(.05, 0, -.10), hd=(0, 0, 0))), (1.2, {})])
    L['victory'] = Clip(1.8, [(0, 'S'), (.3, dict(hr=(-12, 0, 0), hips=(0, .03, -.02), Lw=0, R=(.05, .32, -.72), Rd=(-.35, .15, .93), Ru=(-.9, .1, -.35), L=(.35, .15, .05), Lu=(-.2, -.3, .9), Ld=(-.8, .2, 0), fr=(-.03, .04, 0, 0, 24), fl=(.12, .05, 0, 0, 10))),
                              (.62, dict(L=(.32, .02, .52), Lu=(-.45, -.55, .7), Ld=(-.6, .6, .2), hd=(0, 14, 0), sp=(4, 8, 0))), (.95, dict(L=(.62, .75, -.02), Lu=(.7, .7, -.1), Ld=(-.2, 0, 1), hd=(0, 22, 0), sp=(6, 24, 0), hips=(-.02, .03, -.10))), (1.4, dict(sp=(4, 6, 0), hd=(0, -4, 0), hips=(0, .03, -.02), L=(.1, .35, -.8), Lu=(0, .2, -1), Ld=(1, 0, 0))), (1.8, {})])
    return L
