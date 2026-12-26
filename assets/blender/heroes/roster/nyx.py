"""NYX VARROW, the Unlit. Primary shape: a crescent moon on legs, low and spread. Secondary: peaked cowl and a
smoke cape torn into streamers. Tertiary: bone vertebrae down the back, violet eyes in an empty hood."""
from sgkit.gear import *
from sgkit.rig import Rig
from sgkit.anim import Clip, gait, library, pose

INK = Mat('#1c1826', .72, 0, wear=.35, wearcol='#4c4468', var=.14)
LEATHER = Mat('#2a2233', .5, 0, wear=.6, wearcol='#6d5f86', var=.12)
CAPE = Mat('#17131f', .92, 0, wear=.3, wearcol='#4a3c70', var=.12)
VIOLET = Mat('#8a3dff', .5, 0, emis=.38, wear=0, cav=0, var=0)
EYE = Mat('#a45cff', .4, 0, emis=.6, wear=0, cav=0, var=0)
BONE = Mat('#cdbf9f', .55, 0, wear=.5, wearcol='#fff3d6', var=.08, cav=.7)
STEEL = Mat('#8d86a8', .28, .95, wear=.9, wearcol='#e8defc', var=.06)
SASH = Mat('#4b2a7a', .8, 0, team=.9, wear=.3)
VOID = Mat('#020104', 1., 0, wear=0, cav=0, var=0)


def rig():
    J = dict(hips=(0, 0, .95), spine=(0, 0, 1.06), chest=(.01, 0, 1.24), neck=(.035, 0, 1.47), head=(.06, 0, 1.53), top=(.05, 0, 1.78),
             clav=(.01, .05, 1.42), upperarm=(0, .20, 1.42), forearm=(-.03, .385, 1.20), hand=(.03, .52, 1.0), fingers=(.05, .56, .92))
    r = Rig(1.8, J)
    r.pauldrons(.4)
    for i, (n, y, x) in enumerate((('capel', .20, -.10), ('capec', 0., -.16), ('caper', -.20, -.10))):
        s = np.sign(y)
        r.chain(n, 'chest', [(x, y * .7, 1.44), (x - .10, y * 1.05, 1.18), (x - .19, y * 1.4, .88), (x - .27, y * 1.7, .56), (x - .33, y * 1.9, .24)],
                stiff=.035, damp=.10, wind=1.1, radius=.04, sway=5, phase=i * 1.3)
    r.chain('sash', 'hips', [(.13, .06, .93), (.16, .07, .72), (.17, .07, .48)], stiff=.04, radius=.03)
    r.caps = [('thigh_l', 'shin_l', .085), ('thigh_r', 'shin_r', .085), ('shin_l', 'foot_l', .06), ('shin_r', 'foot_r', .06), ('hips', 'chest', .12)]
    return r


def crescent():
    """Weapon space: grip along X at the origin, belly of the moon towards +Z."""
    out = []
    a = np.radians(np.linspace(-104, 104, 23))
    R = .40
    c = -.20
    path = np.stack([np.sin(a) * R * 1.08, np.zeros(23), c + np.cos(a) * R], 1)
    u = np.linspace(-1, 1, 23)
    w = .165 * (1 - np.abs(u) ** 2.0) ** .85 + .005
    # the inner edge stays a cleaner circle: push the centre line outwards as it widens
    nrm = np.stack([np.sin(a), 0 * a, np.cos(a)], 1)
    path = path + nrm * (w * .16)[:, None]
    # tube 'up' follows the outward normal
    secs = []
    for p, n, ww in zip(path, nrm, w):
        o = [(0, .5), (.011, .22), (.013, -.32), (0, -.5), (-.013, -.32), (-.011, .22)]
        secs.append(np.stack([p + n * (oy * ww) + np.array([0, ox * min(1, ww / .05), 0]) for ox, oy in o]))
    b = orient(grid(np.stack(secs), closed_u=True, sharp=22))
    b.F += [tuple(range(6)), tuple(range(22 * 6, 23 * 6))[::-1]]
    b.mat(STEEL)
    k = np.tile(np.arange(6), 23)
    b.tint('#d9ccff', (k == 0) * 1., rough=.15).tint('#2b2440', ((k == 2) | (k == 3) | (k == 4)) * .55)
    out.append(b)
    # violet inlay riding the inner third
    ia = a[4:-4]
    for sy in (1, -1):
        out.append(tube(np.stack([np.sin(ia) * (R - .02) * 1.08, np.full(len(ia), sy * .0135), c + np.cos(ia) * (R - .032)], 1), .006, 4, caps='pp').mat(VIOLET))
    # handle: bar, bound in leather, forked into the blade
    out.append(tube([(-.15, 0, 0), (0, 0, .0), (.15, 0, 0)], [.014, .018, .014], 6, 5).mat(LEATHER))
    for sg in (1, -1):
        out.append(tube([(sg * .13, 0, 0), (sg * .19, 0, .03), (sg * .235, 0, .10), (sg * .25, 0, .15)], [.018, .016, .014, .009], 6, 6).mat(BONE))
        out.append(ball(.024, 7, 5).move(sg * .14, 0, 0).mat(BONE))
    return out


def build():
    r = rig()
    m = Model(r)
    J = r.J
    s = Sculpt(.03)
    body(r, s, 0, limb=.92, torso=.94, waist=.78, bust=.55, hips=1.02, shoulder=1.02, m_arm=0, m_leg=0)
    b = s.mesh([INK], 2500, .013)
    # wrapped forearms and thighs: painted bands that follow the limb
    b.tint('#4a3f5c', lambda V, u: (np.sin((V[:, 2] + V[:, 1] * .3) * 95) > .1) * ((np.abs(V[:, 1]) > .36) | (V[:, 2] < .42)) * .55)
    m.add(b, tag='body')
    # cowl: hollow hood drawn to a long peak that sweeps back
    H = J['head']
    s = Sculpt(.03)
    s.ell(H + [.012, 0, .115], (.145, .125, .160), 'head', 0)
    s.path([H + [.02, 0, .20], H + [-.10, 0, .275], H + [-.24, 0, .275], H + [-.36, 0, .20]], [.095, .075, .042, .010], 'head', 0, .06)
    s.path([H + [.10, 0, .235], H + [.165, 0, .215]], [.045, .012], 'head', 0, .04)
    s.both('cone', H + [.05, .09, .0], H + [.10, .035, -.085], .05, .03, bone='head', mat=0, k=.04)
    s.cone(H + [-.03, 0, -.05], H + [-.03, 0, -.10], .115, .13, 'neck', 0, .05)
    s.ell(H + [.12, 0, .095], (.135, .088, .118), 'head', 0, .012, op='-')
    s.ell(H + [.20, 0, .06], (.09, .072, .10), 'head', 0, .02, op='-')
    hood = s.mesh([CAPE], 1500, .0105)
    hood.scale(.94, .94, .94, at=H)
    hood.tint('#020104', lambda V, u: smooth(.03, -.01, np.linalg.norm((V - (H + [.12, 0, .095])) / [.135, .088, .118], axis=1) - 1.0) , rough=1., wear=0)
    m.add(hood, tag='hood')
    m.add(ball((.075, .085, .115), 10, 7).move(*(H + [.0, 0, .09])).mat(VOID).bone('head'), tag='hood')
    e = ball((.012, .026, .0095), 8, 5).rot(roll=24).move(*(H + [.082, .036, .105])).mat(EYE).bone('head')
    m.add(e, both=True, tag='hood')
    # cowl trim in team colour
    t = np.linspace(-150, 150, 17)
    rim = np.stack([H[0] + .128 + .012 * np.cos(np.radians(t)), np.sin(np.radians(t)) * .098, H[2] + .092 + np.cos(np.radians(t)) * .128], 1)
    m.add(tube(rim, .0085, 5, caps='pp').mat(SASH).bone('head'), tag='hood')
    # mantle: two overlapping ragged shoulder layers
    for k, (z0, z1, rx, ry, dz) in enumerate(((1.50, 1.24, .225, .31, .10), (1.545, 1.36, .19, .25, .07))):
        rows = [(z0, .02, .085, .10), (z0 - .05, .0, rx * .72, ry * .72), (z1, -.02, rx, ry)]
        q = skirt(rows, 26, 6, gap=0, folds=6 + k, fold=.018, thick=.014, phase=k, hem=lambda a, dz=dz, k=k: -dz * np.abs(((a * (9 + k)) % 1) * 2 - 1) - .05 * (np.abs(a - .5) < .2))
        m.add(q.mat(CAPE).grad('#3a2b5c', (0, 0, z1 + .05), (0, 0, z1 - .12), .6).skin(r, ['chest', 'pauld_l', 'pauld_r'], 2.5), tag='mantle')
    # smoke cape: torn streamers, ends dissolving into violet
    chains = [n for c in r.chains if c['names'][0].startswith('cape') for n in c['names']]
    rs = np.random.RandomState(4)
    for i, y in enumerate(np.linspace(-1, 1, 9)):
        L = 1.22 - .30 * abs(y) + rs.uniform(-.14, .12)
        x0 = -.155 + .07 * y * y
        P = [(x0, y * .17, 1.44), (x0 - .10, y * .25, 1.44 - L * .24), (x0 - .19, y * .33, 1.44 - L * .5), (x0 - .27, y * .40, 1.44 - L * .77), (x0 - .33 - .03 * rs.rand(), y * .46, 1.44 - L)]
        w = [.055, .085, .085, .058, .004]
        q = ribbon(P, w, side=(-y * .45, 1, 0), nu=3, nv=11, thick=.010, curl=.35, wave=.03, waves=1.2, seed=i, tatter=.35)
        q.mat(CAPE).tint('#5a28b0', lambda V, u: smooth(.55, .95, u[:, 1]) * .85).tint('#8a3dff', lambda V, u: smooth(.86, 1., u[:, 1]), emis=.22)
        if i in (2, 6):
            q.tint('#4b2a7a', lambda V, u: smooth(.62, .5, u[:, 1]) * .9, team=.85)
        m.add(q.skin(r, chains, 3), tag='cape')
    # vertebrae down the back, over the cape
    for i in range(6):
        z = 1.44 - i * .075
        x = -.175 - .02 * i
        w = .055 - .005 * i
        q = join([hull([(0, -w, 0), (0, w, 0), (.02, 0, .035), (.02, 0, -.03), (-.045, 0, .012), (-.02, -w * .6, .015), (-.02, w * .6, .015)], .005), tube([(-.02, 0, 0), (-.07, 0, .012), (-.105, 0, -.02)], [.014, .010, .001], 5, caps='op')])
        m.add(q.move(x, 0, z).mat(BONE).bone('capec0' if i > 2 else 'chest'), tag='spine')
    # bone shoulder crescents
    U = J['upperarm_l']
    m.add(tube([U + [-.03, .0, .055], U + [-.05, .085, .10], U + [-.10, .135, .19], U + [-.17, .135, .27]], [(.03, .024), (.034, .024), (.022, .016), (.002, .002)], 7, 9, caps='rp', sect=2.6).mat(BONE).grad('#6d5f4a', U + [-.17, .135, .27], U, .0).bone('pauld_l'), both=True, tag='shoulder')
    m.add(tube([U + [.02, .03, .045], U + [.03, .10, .07], U + [.0, .15, .13]], [(.022, .018), (.022, .017), (.002, .002)], 6, 7, caps='rp').mat(BONE).bone('pauld_l'), both=True, tag='shoulder')
    # bracers, knees, boots
    a, w = J['forearm_l'], J['hand_l']
    m.add(limb_plate(a + (w - a) * .12, w, .056, .046, 230, (-.2, .8, .5), thick=.012, point=.02, ridge=.12).mat(LEATHER).tint('#cdbf9f', lambda V, u: (np.abs(u[:, 0] - .5) < .09) * .9).bone('forearm_l'), both=True, tag='armour')
    k, f = J['shin_l'], J['foot_l']
    m.add(limb_plate(k + [.0, 0, .06], k + (f - k) * .55, .072, .052, 170, (1, .1, 0), thick=.012, point=.05, ridge=.16).mat(LEATHER).grad('#cdbf9f', k + [.05, 0, -.02], k + [.05, 0, .06], .8).bone('shin_l'), both=True, tag='armour')
    m.add(band(f + [.0, 0, .06], (.052, .05), .035, .01, 10).mat(BONE).bone('shin_l'), both=True, tag='armour')
    m.add(tube([J['tiptoe_l'] + [-.03, 0, .012], J['tiptoe_l'] + [.03, 0, .012], J['tiptoe_l'] + [.075, 0, .035]], [.026, .018, .002], 6, 5, caps='op').mat(LEATHER).bone('toe_l'), both=True, tag='armour')
    # belt and sash
    m.add(band((.0, 0, .985), (.115, .15), .05, .012, 16).mat(LEATHER).bone('hips'), tag='belt')
    m.add(band((.0, 0, 1.03), (.108, .138), .022, .010, 16).mat(BONE).bone('hips'), tag='belt')
    m.add(ribbon([(.135, .05, .97), (.17, .06, .84), (.18, .07, .66), (.17, .07, .42)], [.05, .06, .06, .012], nu=4, nv=8, thick=.01, wave=.015, seed=3, tatter=.25).mat(SASH).chain(['sash0', 'sash1'], lambda V, u: u[:, 1]), tag='belt')
    m.add(ribbon([(.13, -.05, .97), (.165, -.06, .86), (.16, -.07, .70)], [.035, .045, .008], nu=3, nv=6, thick=.01, seed=5).mat(CAPE).blend('hips', 'thigh_r', .5), tag='belt')
    m.add(tube([(.10, .13, 1.40), (.13, .02, 1.22), (.09, -.12, 1.08)], (.016, .006), 4, 8, sect=6, up=(1, 0, 0)).mat(LEATHER).skin(r, ['chest', 'spine']), tag='belt')
    # hands and glaives
    for sd in 'lr':
        m.add(put_hand(r, sd, .92, 'grip').mat(LEATHER), tag='hands')
    W = crescent()
    at = held(r, 'r', W, .92)
    for p in W:
        m.add(p, both=True, tag='glaives')
    H_ = hand_frame(r, 'l')
    r.grip['l'] = (H_[:, 1], H_[:, 0])
    r.add('muzzle', 'hand_r', at((0, 0, .24)))
    return m, clips(r), stance()


def stance():
    # knuckles forward and down, moons fanned out like a mantis
    return pose(None, hips=(0, 0, -.17), hr=(-14, 6, 0), sp=(2, 24, 0), hd=(4, -2, 0), hf=.2, R=(.42, .40, -.52), Rd=(-.35, .30, .9), Ru=(.72, .62, .0), Rp=(-.8, .9, -.1),
                L=(.52, .32, -.42), Ld=(-.45, .30, .85), Lu=(.8, .50, .1), Lp=(-.7, 1, -.2), fr=(-.26, .10, 0, 14, 30), fl=(.24, .06, 0, 0, 6), cr=4, cl=4)


def clips(r):
    S = stance()
    r.knee_out = .3
    L = library(r, S, idle_T=2.4, breathe=1.1, lay=((.05, -.3, 1), (.1, 1, .3)), idle=lambda u, s, c: dict(Rd=(.05 * s, 0, 0), Ld=(-.05 * c, 0, 0), hips=(.012 * s, .02 * c, 0)))

    def arms(u, c, s, b):
        return dict(R=(-.55 + .10 * c, .52, -.30 + .05 * b), Rd=(.25, .55, .75), Ru=(-.7, .7, .1), Rp=(-.3, 1, -.5), L=(-.50 - .10 * c, .50, -.30 + .05 * b), Ld=(.25, .55, .75), Lu=(-.7, .7, .1), Lp=(-.3, 1, -.5))
    L['run'] = gait(r, S, duty=.27, reach=1.30, lean=38, bounce=.035, sway=.015, twist=10, chest=12, crouch=.20, lift=.34, arms=arms, head=-8, kick=70)
    # A: right moon sweeps low-right to high-left
    L['basic_a'] = Clip(.42, [(0, 'S'), (.055, dict(sp=(-30, 20, 6), hr=(-20, 6, 0), R=(-.20, .75, -.05), Ru=(-.3, .9, .2), Rd=(.2, .1, .95), L=(.45, .25, -.4))),
                              (.13, dict(hips=(.12, .02, -.21), hr=(16, 10, 0), sp=(36, 22, -6), R=(.88, -.15, -.02), Ru=(.75, -.65, .1), Rd=(-.05, .2, .95), L=(-.15, .6, -.45), fr=(.0, .10, 0, 20, 20))),
                              (.18, dict(sp=(48, 20, -6), R=(.55, -.55, .10), Ru=(.1, -.98, .1))), (.27, dict(sp=(34, 20, 0))), (.42, 'S')], lag=.012)
    # B: left moon backhand across
    L['basic_b'] = Clip(.42, [(0, dict(sp=(24, 22, 0), R=(.45, .2, -.4))), (.055, dict(sp=(40, 18, 0), L=(-.1, .75, .25), Lu=(-.3, .85, .4), Ld=(.3, .2, .9))),
                              (.13, dict(hips=(.12, -.03, -.22), hr=(-22, 8, 0), sp=(-38, 24, 6), L=(.86, -.18, -.18), Lu=(.72, -.6, -.35), Ld=(.2, .5, .85), R=(-.2, .6, -.35))),
                              (.18, dict(sp=(-50, 26, 6), L=(.5, -.55, -.35), Lu=(0, -.9, -.4))), (.27, dict(sp=(-34, 24, 0))), (.42, 'S')], lag=.012)
    # C: spin with both moons out
    L['basic_c'] = Clip(.5, [(0, 'S'), (.06, dict(hr=(-40, 8, 0), sp=(-34, 14, 0), hips=(0, 0, -.24), R=(.3, -.3, -.2), L=(.4, -.2, -.1))),
                             (.15, dict(hr=(150, 10, 0), sp=(20, 14, 0), hips=(.1, 0, -.14), R=(.25, .92, .0), Ru=(.45, .9, 0), Rd=(-.2, .1, .97), L=(-.15, .95, .05), Lu=(-.4, .9, 0), Ld=(-.2, .1, .97), fr=(.15, .1, .04, 30, 0), fl=(-.12, .1, .04, 30, 0), hd=(0, 0, 0), hf=1.)),
                             (.26, dict(hr=(320, 8, 0), sp=(10, 20, 0), hips=(.05, 0, -.18))), (.34, dict(hr=(346, 6, 0), sp=(0, 24, 0), hf=.2, R=S['R'], L=S['L'], Ru=S['Ru'], Lu=S['Lu'], Rd=S['Rd'], Ld=S['Ld'], fr=S['fr'], fl=S['fl'])), (.5, dict(hr=(346, 6, 0)))])
    # shadow lunge: both points forward, body flat
    L['cast_1'] = Clip(.55, [(0, 'S'), (.08, dict(hips=(-.14, 0, -.30), sp=(0, 30, 0), R=(-.3, .5, -.2), L=(-.3, .5, -.2))),
                             (.17, dict(hips=(.22, 0, -.20), hr=(0, 44, 0), sp=(0, 18, 0), hd=(0, -8, 0), R=(.70, .02, .55), L=(.68, .06, .45), Ru=(.75, -.1, .7), Lu=(.75, -.1, .7), Rd=(-.6, .5, .6), Ld=(-.6, .5, .6), fr=(-.80, .05, .22, 62, 5), fl=(-.55, .06, .12, 55, 5))),
                             (.36, dict(R=(.72, .06, .5), L=(.7, .1, .4))), (.55, dict(_='S', hips=(0, 0, -.22)))], wind=lambda t: (-12, 0, .5) if t > .08 else (0, 0, 0), clamp=False)
    L['dash'] = Clip(.4, [(0, dict(hips=(-.05, 0, -.26), sp=(0, 30, 0))), (.09, dict(hips=(.14, 0, -.28), hr=(0, 48, 0), sp=(0, 16, 0), hd=(0, -10, 0), R=(-.75, .4, -.1), L=(-.75, .4, -.1), Ru=(-.9, .4, 0), Lu=(-.9, .4, 0), fr=(.45, .03, .16, 10, 5), fl=(-.75, .05, .18, 60, 5))),
                          (.27, dict(hr=(0, 42, 0))), (.4, dict(_='S', hips=(0, 0, -.22)))], wind=lambda t: (-16, 0, .5) if t > .02 else (0, 0, 0), clamp=False)
    # glaive fan: arms cross then fling open
    L['cast_2'] = Clip(.6, [(0, 'S'), (.13, dict(hips=(-.05, 0, -.26), hr=(0, 0, 0), sp=(0, 34, 0), R=(.35, -.45, .02), L=(.4, -.45, -.12), Ru=(.2, -.95, .2), Lu=(.2, -.95, .2), hd=(0, 0, 0))),
                            (.23, dict(hips=(.12, 0, -.13), sp=(0, -10, 0), R=(.55, .75, .18), L=(.55, .75, .18), Ru=(.65, .75, .1), Lu=(.65, .75, .1), Rd=(-.1, 0, 1), Ld=(-.1, 0, 1))),
                            (.31, dict(R=(.25, .92, .22), L=(.25, .92, .22), sp=(0, -16, 0))), (.6, 'S')])
    # smoke veil: folds in on itself behind the moons
    L['cast_3'] = Clip(.55, [(0, 'S'), (.1, dict(R=(.2, .7, .5), L=(.2, .7, .5), sp=(0, -6, 0), hips=(0, 0, -.05))),
                             (.24, dict(hips=(0, 0, -.42), sp=(0, 40, 0), hd=(0, 14, 0), R=(.45, -.35, .05), L=(.5, -.35, -.05), Ru=(.5, -.6, .6), Lu=(.5, -.6, .6), Rd=(-.2, .8, .5), Ld=(-.2, .8, .5))),
                             (.36, dict(hips=(0, 0, -.44))), (.55, 'S')], wind=lambda t: (0, 0, 7) if t < .3 else (0, 0, 0))
    # eventide: rise, vanish into a spin of blades, land low
    spin = dict(R=(.2, .95, .1), L=(-.1, .95, .15), Ru=(.3, .95, 0), Lu=(-.3, .95, 0), Rd=(-.1, .1, 1), Ld=(-.1, .1, 1), hf=1.)
    L['ult'] = Clip(1.1, [(0, 'S'), (.16, dict(hips=(0, 0, -.40), sp=(-30, 34, 0), R=(.35, -.4, 0), L=(.4, -.4, -.1))),
                          (.32, dict(hips=(0, 0, .16), hr=(200, 0, 0), sp=(0, -4, 0), fr=(-.1, .05, .35, 50, 5), fl=(.1, .05, .5, 30, 5), hd=(0, 0, 0), **spin)),
                          (.58, dict(hips=(.05, 0, .20), hr=(560, 8, 6), fr=(.1, .05, .5, 40, 5), fl=(-.1, .05, .38, 50, 5))),
                          (.74, dict(hips=(.08, 0, -.30), hr=(706, 24, 0), sp=(0, 30, 0), hf=.2, R=(.55, .62, -.3), L=(.55, .62, -.25), Ru=(.6, .75, -.2), Lu=(.6, .75, -.2), fr=(-.42, .14, 0, 30, 25), fl=(.36, .10, 0, 0, 8))),
                          (.84, dict(hips=(.08, 0, -.36))), (1.1, dict(_='S', hr=(706, 6, 0)))])
    L['victory'] = Clip(1.6, [(0, 'S'), (.3, dict(hips=(0, 0, -.02), hr=(0, 0, 0), sp=(0, -4, 0), hd=(0, 10, 0), R=(.3, -.35, -.25), L=(.35, -.35, -.35), Ru=(.3, -.9, 0), Lu=(.3, -.9, 0), Rd=(-.1, 0, 1), Ld=(-.1, 0, 1), fr=(0, .03, 0, 0, 14), fl=(.05, .03, 0, 0, 14))),
                              (.62, dict(hips=(0, 0, -.01), sp=(0, -14, 0), hd=(0, -12, 0), R=(.1, .62, .72), L=(.1, .62, .72), Ru=(.0, .75, .6), Lu=(.0, .75, .6), Rd=(0, -.7, .7), Ld=(0, -.7, .7), cr=10, cl=10)),
                              (.85, dict(R=(.1, .6, .78), L=(.1, .6, .78))), (1.6, {})], wind=lambda t: (0, 0, 5 if .3 < t < .8 else 1))
    return L
