"""VOLTA REYES, the Stormheart. Primary shape: a dancer's S-curve inside three tilted tesla rings. Secondary:
lightning hair thrown up and back, oversized coil gauntlets. Tertiary: undercut, copper conductors down the spine."""
from sgkit.gear import *
from sgkit.rig import Rig, mslerp
from sgkit.anim import Clip, gait, library, pose

TEAL = Mat('#0c6f78', .48, 0, wear=.4, wearcol='#4fd0d2', var=.08)
DEEP = Mat('#0b2f3a', .55, 0, wear=.4, wearcol='#2f7f8c', var=.08)
COPPER = Mat('#c8713a', .28, .95, wear=.7, wearcol='#ffd2a0', var=.08, cav=.7)
VERD = Mat('#3f9c8a', .6, .4, wear=.6, wearcol='#c8713a', var=.15)
BLACK = Mat('#15181c', .5, .2, wear=.6, wearcol='#59646e')
BOLT = Mat('#5cc8ff', .3, 0, emis=.28, wear=0, cav=0, var=0)
WHITE = Mat('#c4ecff', .3, 0, emis=.42, wear=0, cav=0, var=0)
SKIN = Mat('#c98f66', .55, 0, wear=0, cav=.3, var=.03)
LIP = Mat('#a34a48', .4, 0, wear=0, var=0)
BROW = Mat('#241a1c', .6, 0, wear=0, var=.1)
HAIR = Mat('#2a96ff', .3, 0, emis=.17, wear=0, cav=0, var=0)
TEAM = Mat('#1f8f9a', .7, 0, team=.95, wear=.25)


def rig():
    J = dict(hips=(0, 0, .93), spine=(.005, 0, 1.02), chest=(0, 0, 1.15), neck=(-.01, 0, 1.375), head=(0, 0, 1.44), top=(0, 0, 1.68),
             clav=(0, .035, 1.33), upperarm=(-.005, .165, 1.325), forearm=(-.025, .325, 1.12), hand=(.02, .445, .93), fingers=(.035, .485, .855),
             thigh=(0, .085, .905), shin=(.022, .095, .49), foot=(-.012, .098, .085), toe=(.10, .105, .020), tiptoe=(.165, .108, .015))
    r = Rig(1.7, J)
    r.pauldrons(.4)
    r.follow = 'lr'
    for i, (R, _) in enumerate(((.47, 0), (.36, 0), (.56, 0))):
        r.add('ring%d' % i, 'hips', (0, 0, [.93, 1.17, .66][i]))
    r.chain('haira', 'head', [(-.03, 0, 1.62), (-.10, 0, 1.76), (-.22, 0, 1.86), (-.37, 0, 1.89), (-.52, 0, 1.85)], stiff=.16, damp=.08, grav=-.35, wind=.5, sway=9, cols=False)
    r.chain('hairb', 'head', [(-.07, .03, 1.56), (-.19, .04, 1.66), (-.33, .05, 1.70), (-.47, .05, 1.66)], stiff=.14, damp=.08, grav=-.3, wind=.5, sway=11, phase=2., cols=False)
    for n, y, ph in (('sashl', .06, 0), ('sashr', -.06, 1.8)):
        r.chain(n, 'hips', [(-.10, y, .97), (-.17, y * 1.7, .78), (-.23, y * 2.4, .55), (-.28, y * 3, .33)], stiff=.04, damp=.09, grav=.7, radius=.03, sway=6, phase=ph)
    r.caps = [('thigh_l', 'shin_l', .08), ('thigh_r', 'shin_r', .08), ('shin_l', 'foot_l', .06), ('shin_r', 'foot_r', .06)]
    return r


def tesla(R, n=3):
    """Copper ring in the XY plane with n coil nodes; symmetric so it can loop every 1/n turn."""
    P = [ring(R, (.013, .021), 30, 4, sect=6).mat(COPPER), ring(R + .013, .0065, 30, 3).mat(BOLT)]
    for i in range(n):
        a = i * TAU / n
        c = A([math.cos(a), math.sin(a), 0]) * R
        t = A([-math.sin(a), math.cos(a), 0])
        pr = [(0, -.075), (.022, -.075), (.026, -.055), (.040, -.044), (.026, -.032), (.044, -.018), (.028, 0), (.044, .018), (.026, .032), (.040, .044), (.026, .055), (.022, .075), (0, .075)]
        q = lathe(pr, 7, sharp=100).mat(COPPER).tint('#15181c', lambda V, u: (np.hypot(V[:, 0], V[:, 1]) < .030) * .9, metal=.2)
        P.append(q.place(c, norm(c), t))
        P.append(ball(.026, 7, 5).move(*(c * (1 + .052 / R))).mat(WHITE))
    return P


def build():
    r = rig()
    m = Model(r)
    J = r.J
    H = J['head']
    s = Sculpt(.028)
    body(r, s, 0, limb=.90, torso=.92, waist=.72, bust=.72, hips=1.10, shoulder=.94, m_leg=0)
    b = s.mesh([DEEP], 2200, .0125)
    n = vnormals(b.V, b.F)
    skin = lambda V: np.clip(smooth(1.365, 1.38, V[:, 2]) * (np.abs(V[:, 1]) < .085) + smooth(.195, .205, np.abs(V[:, 1])) * (V[:, 2] > .9) * (V[:, 2] < 1.34) * (np.abs(V[:, 1]) < .36), 0, 1)
    b.tint('#0c6f78', lambda V, u: (V[:, 2] < .93) * (np.abs(n[:, 1]) > .62) * .95)      # side panels lengthen the legs
    b.tint('#0c6f78', lambda V, u: (V[:, 2] > 1.10) * (V[:, 2] < 1.36) * .9)
    b.tint('#c98f66', lambda V, u: skin(V), rough=.55, wear=0)
    b.tint('#c98f66', lambda V, u: smooth(1.075, 1.065, V[:, 2]) * smooth(.985, .995, V[:, 2]) * (np.abs(V[:, 1]) < .2), rough=.55, wear=0)
    m.add(b, tag='body')
    # cropped jacket hem, collar, conductors
    m.add(skirt([(1.195, 0, .098, .118), (1.13, .0, .092, .112), (1.085, .002, .088, .106)], 20, 4, gap=40, folds=0, thick=.014, trim=(0, .2)).mat(TEAL).border('#c8713a', 0, .2, metal=.7, rough=.3).skin(r, ['chest', 'spine']), tag='jacket')
    m.add(skirt([(1.445, -.02, .080, .086), (1.40, -.015, .070, .072), (1.355, -.01, .090, .098)], 16, 4, gap=80, folds=0, thick=.013).mat(TEAL).tint('#c8713a', lambda V, u: smooth(.15, .02, u[:, 1]), metal=.7).bone('chest'), tag='jacket')
    for i in range(6):       # insulator stack down the spine
        z = 1.33 - i * .062
        q = lathe([(.0, 0), (.016, 0), (.030 - i * .002, .010), (.016, .018), (.022, .026), (.010, .036), (0, .036)], 8).rot(pitch=-90)
        x = -.098 - .012 * math.sin(i / 5 * math.pi) if i < 3 else -.082
        m.add(q.move(x, 0, z).mat(COPPER).bone('chest' if i < 3 else 'spine' if i < 5 else 'hips'), tag='jacket')
        m.add(ball(.009, 6, 4).move(x - .040, 0, z).mat(BOLT).bone('chest' if i < 3 else 'spine' if i < 5 else 'hips'), tag='jacket')
    for sg in (1, -1):
        m.add(tube([(-.10, 0, 1.30), (-.105, sg * .06, 1.335), (-.05, sg * .13, 1.365), (.0, sg * .16, 1.372)], .0085, 5, 7).mat(COPPER).blend('chest', 'pauld_l' if sg > 0 else 'pauld_r', lambda V, u: smooth(.6, 1, u[:, 1]) * .6), tag='jacket')
    U = J['upperarm_l']
    # shoulder: small copper toroid stack
    for k, (R, z) in enumerate(((.062, .010), (.050, .034), (.036, .054))):
        m.add(ring(R, .0125, 14, 5).rot(roll=-38).move(*(U + [0, .020 + z * .62, .006 + z * .8])).mat(COPPER if k != 1 else TEAL).bone('pauld_l'), both=True, tag='jacket')
    m.add(ball(.020, 7, 5).move(*(U + [0, .066, .064])).mat(BOLT).bone('pauld_l'), both=True, tag='jacket')
    # face, undercut, hair of lightning
    for p in face(r, SKIN, LIP, BROW, '#2fb6e0', 1500, jaw=.92, tilt=.001):
        m.add(p, tag='face')
    s = Sculpt(.012)
    s.ell(H + [-.010, 0, .142], (.099, .080, .104), 'head', 0)
    s.ell(H + [.120, 0, .080], (.085, .10, .105), 'head', 0, .012, op='-')
    s.ell(H + [-.03, 0, .005], (.12, .12, .055), 'head', 0, .012, op='-')
    m.add(s.mesh([BROW], 420, .011).tint('#3a5a66', lambda V, u: (np.abs(np.sin((V[:, 2] + V[:, 0] * .4) * 130)) < .25) * .8), tag='hair')
    hair = {c['names'][0][:5]: c for c in r.chains if c['names'][0].startswith('hair')}

    def bolt(path, w0, names, seed, zig=.035, flat=.40, n=7, hot=0.):
        """Broad jagged blade of electricity, white at the root and blue at the tip."""
        P = resample(path, n)
        T = norm(np.gradient(P, axis=0))
        N = norm(np.cross(T, [0, 1, 0]))
        z = np.where((np.arange(n) + seed) % 2, 1., -1.) * zig * np.linspace(.3, 1.2, n)
        z[0] = 0
        P = P + N * z[:, None]
        w = np.array([.75, 1., .92, .78, .60, .38, .03])[:n] * w0 if n == 7 else np.linspace(1, .04, n) * w0
        q = tube(P, np.stack([w * flat, w], 1), 4, up=(0, 0, 1), caps='op', sharp=30, linear=True).mat(HAIR)
        q.tint('#c8f0ff', lambda V, u: smooth(.35 + hot, .0, u[:, 1]) * .85, emis=.24).tint('#0f55e6', lambda V, u: smooth(.55, 1., u[:, 1]) * .85, emis=.30)
        return q.chain(names, lambda V, u: u[:, 1])
    a, bb = hair['haira'], hair['hairb']
    for i, (dx, dy, lift, L, w) in enumerate(((.05, 0, .03, 1.02, .088), (0, .050, -.02, .92, .074), (0, -.050, -.01, .95, .074), (.075, .018, .10, .74, .066), (-.03, .0, -.05, .86, .078))):
        c = a['pts']
        q = c[0] + (c - c[0]) * L + np.linspace(0, 1, 5)[:, None] * [0, dy * 2.0, lift] + [dx, dy * .75, -.045 - abs(dy) * .5]
        m.add(bolt(q, w, a['names'], i, hot=.15 if i in (0, 3) else 0), tag='hair')
    for i, (dy, L, w) in enumerate(((0, 1., .070), (.052, .80, .052), (-.055, .84, .052))):
        c = bb['pts'] * [1, 0, 1]
        q = c[0] + (c - c[0]) * L + np.linspace(0, 1, len(c))[:, None] * [0, dy * 2, 0] + [0, dy * .9, 0]
        m.add(bolt(q, w, bb['names'], 20 + i), tag='hair')
    # fringe: one bolt falling across the brow
    m.add(bolt([H + [.03, -.02, .235], H + [.115, -.035, .235], H + [.150, -.058, .175], H + [.128, -.078, .110]], .046, ['head'], 40, .012), tag='hair')
    m.add(tube([H + [.0, .078, .125], H + [.015, .088, .095], H + [.0, .086, .070]], .005, 4, 5).mat(COPPER).bone('head'), tag='face')
    # conductor paint under the eyes
    m.add(tube([H + [.093, .022, .100], H + [.080, .050, .098]], .0028, 4, 2, caps='pp').mat(BOLT).bone('head'), both=True, tag='face')
    # coil gauntlets: big, stacked, glowing between the turns
    for sd in 'lr':
        e, h, f = J['forearm_' + sd], J['hand_' + sd], J['fingers_' + sd]
        d = norm(h - e)
        L = np.linalg.norm(h - e)
        pr, rowc = [(.036, .015)], [0]
        for k in range(6):
            z, R = .035 + k * .031, .062 + k * .0055
            pr += [(R - .012, z - .012), (R + .008, z - .007), (R + .008, z + .007), (R - .012, z + .012)]
            rowc += [2, 1, 1, 2]
        pr.append((.046, L))
        rowc.append(0)
        q = lathe(pr, 12, sharp=100).mat(BLACK)
        rw = np.array([int(np.argmin([abs(zz - a_[1]) + abs(math.hypot(x, y) - a_[0]) for a_ in pr])) for x, y, zz in q.V])
        rc = np.array(rowc)[rw]
        q.tint('#c8713a', (rc == 1) * 1., metal=.95, rough=.28, wear=.6).tint('#5ac8ff', (rc == 2) * 1., emis=.22)
        G = [q]
        G.append(lathe([(.060, L - .045), (.088, L - .035), (.092, L - .010), (.076, L + .010), (.050, L + .012)], 14).mat(TEAL))
        G.append(ring(.090, .007, 16, 4).move(0, 0, L - .022).mat(COPPER))
        for k in range(3):
            t = math.radians(90 + 120 * k)
            G.append(tube([(math.cos(t) * .088, math.sin(t) * .088, L - .03), (math.cos(t) * .112, math.sin(t) * .112, L + .005), (math.cos(t) * .108, math.sin(t) * .108, L + .055)], [.010, .010, .003], 5, 5, caps='rp').mat(COPPER))
        for q in G:
            m.add(q.place(e, (1, 0, 0), d).bone('forearm_' + sd), tag='gauntlets')
        m.add(put_hand(r, sd, 1.12, 'open', fat=1.1).mat(BLACK).tint('#c8713a', lambda V, u: smooth(.075, .10, np.linalg.norm(V - h, axis=1)) * .9, metal=.7), tag='gauntlets')
        Hf = hand_frame(r, sd)
        m.add(ball((.024, .024, .012), 8, 5).xf(np.abs(np.linalg.det(Hf)) * Hf, h + Hf @ A([.05, 0, -.03])).mat(WHITE).bone('hand_' + sd), tag='gauntlets')
    # belt, hip wrap, twin sashes
    m.add(band((0, 0, .965), (.098, .128), .042, .012, 18).mat(COPPER).bone('hips'), tag='sash')
    m.add(lathe([(0, 0), (.030, 0), (.034, .010), (.020, .018), (0, .018)], 10).rot(pitch=90).move(.108, 0, .965).mat(COPPER).bone('hips'), tag='sash')
    m.add(ball((.012, .017, .017), 7, 5).move(.126, 0, .965).mat(WHITE).bone('hips'), tag='sash')
    sk = skirt([(.965, -.005, .100, .130), (.90, -.012, .128, .160), (.80, -.03, .155, .190)], 22, 6, gap=120, folds=5, fold=.012, thick=.010, hem=lambda a: -.16 * np.exp(-((a - .5) / .22) ** 2), trim=(0, .08)).mat(TEAM)
    sk.border('#c8713a', 0, .08, team=0, metal=.7, rough=.3)
    m.add(sk.skin(r, ['hips', 'thigh_l', 'thigh_r', 'sashl0', 'sashr0'], 2.5).mixw('hips', lambda V, u: smooth(.5, 0, u[:, 1])), tag='sash')
    for n, sg in (('sashl', 1), ('sashr', -1)):
        c = [c for c in r.chains if c['names'][0] == n + '0'][0]
        q = ribbon(c['pts'] + [-.006, 0, 0], [.040, .066, .070, .045], side=(-.3 * sg, 1, 0), nu=5, nv=10, thick=.009, wave=.016, waves=1.6, seed=sg + 2, folds=(1.5, .008), trim=(0, .10)).mat(TEAM)
        q.border('#7fd8ff', 0, .10, team=0, emis=.22)
        m.add(q.chain(c['names'], lambda V, u: u[:, 1]), tag='sash')
    # boots with copper heels and shin conductors
    k, f = J['shin_l'], J['foot_l']
    m.add(lathe([(.046, .0), (.058, .005), (.052, .05), (.050, .09)], 12).place(k + [-.004, 0, -.07], (1, 0, 0), norm(f - k)).mat(COPPER).bone('shin_l'), both=True, tag='boots')
    m.add(limb_plate(k + [.0, 0, .055], k + (f - k) * .40, .068, .058, 130, (1, 0, 0), thick=.012, nu=5, nv=5, point=.05, ridge=.12).mat(TEAL).bone('shin_l'), both=True, tag='boots')
    m.add(tube([k + [.058, 0, .02], k + [.052, 0, -.10], k + [.030, 0, -.24]], (.006, .004), 4, 4, caps='pp').mat(BOLT).bone('shin_l'), both=True, tag='boots')
    m.add(tube([f + [-.030, 0, .02], f + [-.052, 0, -.03], f + [-.058, 0, -.082]], [.020, .013, .009], 6, 4, caps='of').mat(COPPER).bone('foot_l'), both=True, tag='boots')
    m.add(tube([J['toe_l'] + [-.01, 0, .010], J['tiptoe_l'] + [-.02, 0, .008], J['tiptoe_l'] + [.028, 0, .008]], [(.034, .024), (.028, .020), (.006, .006)], 8, 4, caps='op').mat(COPPER).bone('toe_l'), both=True, tag='boots')
    # rings
    for i, R in enumerate((.47, .36, .56)):
        c = r.pos[r.idx('ring%d' % i)]
        for p in tesla(R):
            m.add(p.move(*c).bone('ring%d' % i), tag='rings')
    r.add('muzzle', 'hand_r', J['hand_r'] + norm(J['fingers_r'] - J['hand_r']) * .22)
    return m, clips(r), stance()


def stance():
    return pose(None, hips=(0, .035, -.045), hr=(-16, -2, -5), sp=(14, -2, 9), hd=(2, -2, -2), hf=.1, R=(.52, .30, -.18), Rp=(-.6, .6, -.9), L=(-.10, .62, -.46), Lp=(-.6, .5, .2),
                fr=(.17, .03, 0, 12, 12), fl=(-.12, .05, 0, 0, 32), cr=2, cl=2)


TILT = [(11, 9), (-13, -8), (-7, 6)]


def clips(r):
    S = stance()
    r.knee_out = .15

    def spin(clip, t, u, p):
        """Rings precess; each clip turns them a whole number of thirds so loops close."""
        turns = max(1, round(clip.dur / 1.1)) if clip.loop else clip.dur / 1.1
        out = {}
        a1, a2 = float(p['a1'][0]), float(p['a2'][0])
        for i, (pt, rl) in enumerate(TILT):
            s = (1, -1, 1)[i]
            ang = s * 120 * u * turns * (1 if clip.loop else 1)
            k = 1 - a1
            v = A([0, 0, r.pos[r.idx('ring%d' % i)][2] - r.pos[r.idx('hips')][2] + a2 * [.10, .75, -.30][i] + .012 * math.sin(2 * math.pi * u + i)])
            lv = .85
            if clip is L['death']:          # the field fails and the rings clatter flat
                f = float(smooth(.18 + .06 * i, .50 + .06 * i, u))
                v = v * (1 - f) + A([-.10 * i, .06 * (i - 1), -.02 + .035 * i]) * f
                k, lv, ang = 1 - f, .85 + .15 * f, ang + 60 * f
            Rl = mslerp(np.eye(3), eul(*p['hr']), lv).T      # gyroscopic: level whatever the hips do
            out['ring%d' % i] = (eul(*p['hr']).T @ v - A([0, 0, r.pos[r.idx('ring%d' % i)][2] - r.pos[r.idx('hips')][2]]), Rl @ eul(0, pt * k, rl * k) @ eul(ang + a1 * s * 90, 0, 0))
        return out
    r.extra = spin
    L = {}
    L = library(r, S, idle_T=2.4, breathe=1., idle=lambda u, s, c: dict(hips=(0, .030 * s, .010 * math.cos(12.566 * u)), hr=(5 * s, 0, 4 * s), sp=(-6 * s, 0, -6 * s), R=(.05 * s, .04 * c, .07 * s), L=(.04 * c, -.03 * s, .09 * c), hd=(0, 0, 3 * s)))

    def arms(u, c, s, b):
        return dict(R=(-.28 - .22 * c, .55, -.42 + .08 * s), Rp=(-.6, .5, -.4), L=(-.28 + .22 * c, .55, -.42 - .08 * s), Lp=(-.6, .5, -.4))
    L['run'] = gait(r, S, duty=.25, reach=1.26, lean=16, bounce=.055, sway=.02, twist=14, chest=14, crouch=.07, lift=.34, arms=arms, kick=76)
    # arc lash: a whip off the right palm, then the left, then both out of a pirouette
    L['basic_a'] = Clip(.45, [(0, 'S'), (.06, dict(sp=(-28, -4, 4), R=(-.35, .55, .38), Rp=(-.2, 1, 0), hips=(-.04, .02, -.05))), (.14, dict(hips=(.10, 0, -.10), hr=(14, 6, 0), sp=(30, 8, -4), R=(.98, -.06, .04), L=(-.45, .6, .1), fl=(-.22, .05, 0, 30, 30))),
                              (.20, dict(R=(.90, -.30, -.12), sp=(38, 10, -5))), (.45, 'S')], lag=.014)
    L['basic_b'] = Clip(.45, [(0, 'S'), (.06, dict(sp=(28, -2, -2), hr=(6, 0, 0), L=(-.30, .6, .35), Lp=(-.2, 1, 0), R=(.4, .2, -.3))), (.14, dict(hips=(.10, 0, -.10), hr=(-20, 6, 0), sp=(-30, 8, 4), L=(.98, -.06, .06), R=(-.45, .6, .0))), (.20, dict(L=(.90, -.30, -.10), sp=(-38, 10, 5))), (.45, 'S')], lag=.014)
    L['basic_c'] = Clip(.55, [(0, 'S'), (.07, dict(hr=(-50, 0, 0), sp=(-30, 4, 0), hips=(0, 0, -.12), R=(.25, -.25, .05), L=(.3, -.2, -.1))),
                              (.18, dict(hr=(170, 0, 0), sp=(24, -4, 0), hips=(.04, 0, .03), R=(.2, .95, .12), L=(-.1, .95, .15), hf=1., hd=(0, 0, 0), fr=(.0, .0, .02, 48, 0), fl=(.16, -.02, .40, 40, 20))),
                              (.30, dict(hr=(338, 4, 0), sp=(8, 8, 0), hips=(.08, 0, -.10), hf=.1, R=(.92, .02, .10), L=(.90, .05, .02), fr=(.17, .03, 0, 0, 12), fl=(-.18, .05, 0, 24, 32))), (.38, dict(R=(.88, .1, .06), L=(.86, .12, 0))), (.55, dict(_='S', hr=(344, -2, -5)))], lag=.01)
    # ball lightning: gathers between the palms and is pushed out
    L['cast_1'] = Clip(.6, [(0, 'S'), (.14, dict(hr=(-34, 0, 0), sp=(-30, 4, 0), hips=(-.06, 0, -.14), R=(.10, .12, -.32), L=(.42, -.55, -.22), Rp=(-.8, 1, 0), Lp=(-.4, 1, 0))), (.27, dict(hr=(4, 8, 0), sp=(6, 8, 0), hips=(.12, 0, -.14), R=(.88, -.10, .06), L=(.90, -.10, -.02), fr=(.30, .03, 0, 0, 8), fl=(-.28, .05, 0, 38, 30))), (.38, dict(R=(.92, -.05, .1), L=(.92, -.05, .04))), (.6, 'S')])
    # thunder step: coils tight, snaps open
    L['cast_2'] = Clip(.5, [(0, 'S'), (.10, dict(hr=(-70, 0, 0), sp=(-20, 18, 0), hips=(0, 0, -.26), R=(.3, -.4, -.1), L=(.3, -.4, -.2), a1=1.)), (.20, dict(hr=(20, 14, 0), sp=(10, -14, 0), hips=(.05, 0, .06), R=(.25, .85, .45), L=(-.25, .9, -.10), fr=(.20, .05, .28, 20, 10), fl=(-.35, .05, .10, 60, 20), a1=.3)), (.32, dict(hr=(0, 6, 0), hips=(0, 0, -.12), fr=S['fr'], fl=S['fl'], a1=0.)), (.5, 'S')])
    # conductor: one arm lifts like a baton
    L['cast_3'] = Clip(.6, [(0, 'S'), (.13, dict(R=(.45, -.15, -.45), sp=(18, 12, 4), hips=(0, .02, -.12), hd=(0, 8, 0))), (.28, dict(R=(.18, .22, .95), Rp=(-.2, 1, 0), L=(.10, .80, .10), sp=(-6, -16, -6), hips=(0, -.02, .02), hd=(0, -20, 0), cr=16, a2=.35, fl=(-.15, .05, 0, 34, 30))), (.40, dict(R=(.14, .26, .97), a2=.5)), (.6, 'S')])
    # thunderdome: rises on point, rings fly apart and flatten, arms crash down
    L['ult'] = Clip(1.2, [(0, 'S'), (.16, dict(hips=(0, 0, -.28), hr=(-20, 0, 0), sp=(-16, 24, 0), R=(.35, -.35, -.3), L=(.35, -.35, -.35), hd=(0, 10, 0))),
                          (.42, dict(hips=(0, 0, .16), hr=(180, 0, 0), sp=(0, -20, 0), hd=(0, -26, 0), hf=.9, R=(.05, .40, .92), L=(.05, .40, .92), Rp=(-.2, 1, 0), Lp=(-.2, 1, 0), a1=1., a2=1., fr=(.0, .0, .18, 60, 0), fl=(-.10, .0, .34, 60, 10), cr=16, cl=16)),
                          (.66, dict(hips=(0, 0, .20), hr=(400, 0, 0), a2=1.1)), (.80, dict(hips=(.04, 0, -.30), hr=(344, 14, 0), sp=(0, 28, 0), hf=.1, hd=(0, 0, 0), R=(.45, .60, -.55), L=(.45, .60, -.55), cr=0, cl=0, fr=(.26, .08, 0, 0, 12), fl=(-.30, .08, 0, 40, 30), a2=.4)),
                          (.92, dict(hips=(.04, 0, -.33), a2=.5)), (1.2, dict(_='S', hr=(344, -2, -5)))], wind=lambda t: (0, 0, 6 if .2 < t < .7 else 0))
    L['dash'] = Clip(.4, [(0, dict(hips=(-.04, 0, -.16), sp=(0, 14, 0))), (.09, dict(hips=(.12, 0, -.06), hr=(0, 24, 0), sp=(10, -4, 0), hd=(0, -8, 0), R=(.65, .35, .30), L=(-.60, .55, .25), fr=(.62, .03, .30, -6, 5), fl=(-.80, .05, .30, 66, 5))), (.27, dict(hr=(0, 20, 0), fr=(.55, .03, .22, 0, 5))), (.4, dict(_='S', hips=(0, 0, -.12)))], wind=lambda t: (-16, 0, .5) if t > .02 else (0, 0, 0), clamp=False)
    L['victory'] = Clip(1.7, [(0, 'S'), (.18, dict(hr=(-60, 0, 0), sp=(-20, 8, 0), hips=(0, 0, -.14), R=(.3, -.3, 0), L=(.3, -.3, -.1))), (.55, dict(hr=(344, 0, 0), sp=(6, -10, 0), hips=(0, 0, .03), hf=.8, hd=(0, 0, 0), R=(.1, .55, .80), L=(-.1, .85, .15), fr=(0, 0, .02, 48, 0), fl=(.10, .0, .42, 50, 20))), (.80, dict(hr=(700, 0, 0), a2=.4)),
                              (1.05, dict(hr=(704, -4, -6), sp=(12, -12, 12), hf=.1, hd=(4, -10, 4), hips=(0, .05, -.04), R=(.10, .30, .95), Rp=(-.2, 1, 0), L=(.05, .35, -.55), Lp=(-.6, 1, .2), fr=(.20, .06, 0, 10, 14), fl=(-.06, .04, 0, 0, 30), a2=.5, cr=12)), (1.7, {})])
    return L
