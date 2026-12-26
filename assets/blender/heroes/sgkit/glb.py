"""Minimal GLB writer for docs/CONTRACTS.md: one skinned mesh, one skin, sixteen clips, no textures."""
import json
import struct
import numpy as np

C = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], float)   # Blender (x, y, z) -> glTF (x, z, -y)


class Bin:
    def __init__(self):
        self.b, self.views, self.acc = bytearray(), [], []

    def add(self, arr, kind, normalized=False, target=None, minmax=False, shared=False):
        """shared: append into one long buffer view (animation data), which keeps the JSON small."""
        arr = np.ascontiguousarray(arr)
        if shared:
            if not getattr(self, 'open', False):
                self.open = True
                self.views.append(dict(buffer=0, byteOffset=len(self.b), byteLength=0))
            v = self.views[-1]
            off = len(self.b) - v['byteOffset']
            self.b += arr.tobytes()
            v['byteLength'] += arr.nbytes
            a = dict(bufferView=len(self.views) - 1, byteOffset=off, componentType=5126, count=len(arr), type=kind)
            if minmax:
                a['min'], a['max'] = [short(arr.min())], [short(arr.max())]
            self.acc.append(a)
            return len(self.acc) - 1
        while len(self.b) % 4:
            self.b.append(0)
        v = dict(buffer=0, byteOffset=len(self.b), byteLength=arr.nbytes)
        if target:
            v['target'] = target
        self.b += arr.tobytes()
        self.views.append(v)
        ct = {'f4': 5126, 'u1': 5121, 'u2': 5123, 'u4': 5125}[arr.dtype.str[1:]]
        a = dict(bufferView=len(self.views) - 1, componentType=ct, count=len(arr), type=kind)
        if normalized:
            a['normalized'] = True
        if minmax:
            f = arr.reshape(len(arr), -1)
            a['min'], a['max'] = [short(x) for x in f.min(0)], [short(x) for x in f.max(0)]
        self.acc.append(a)
        return len(self.acc) - 1


def short(x):
    """Shortest decimal that round-trips a float32."""
    return float(np.format_float_positional(np.float32(x), unique=True))


def u16n(x):
    return np.round(np.clip(x, 0, 1) * 65535).astype(np.uint16)


def write(path, name, rig, mesh, clips):
    """clips: {name: (tracks, duration)}; tracks: [(bone index, 'rotation'|'translation', times, values)]."""
    B = Bin()
    pos = (mesh['pos'] @ C.T).astype(np.float32)
    nrm = mesh['nrm'] @ C.T
    nrm = (nrm / np.linalg.norm(nrm, axis=1, keepdims=True)).astype(np.float32)
    w = np.floor(mesh['jw'] * 255 + .5).astype(int)
    w[np.arange(len(w)), 0] += 255 - w.sum(1)
    idx = mesh['idx'].ravel()
    # cache-friendlier order is not needed at this size; keep triangles as authored
    attrs = dict(
        POSITION=B.add(pos, 'VEC3', target=34962, minmax=True),
        NORMAL=B.add(nrm, 'VEC3', target=34962),
        COLOR_0=B.add(u16n(np.hstack([mesh['col'], mesh['ao'][:, None]])), 'VEC4', True, 34962),
        TEXCOORD_0=B.add(u16n(mesh['rm']), 'VEC2', True, 34962),
        TEXCOORD_1=B.add(u16n(mesh['et']), 'VEC2', True, 34962),
        JOINTS_0=B.add(mesh['ji'].astype(np.uint16), 'VEC4', target=34962),
        WEIGHTS_0=B.add(w.astype(np.uint8), 'VEC4', True, 34962))
    ind = B.add(idx.astype(np.uint16 if len(pos) < 65535 else np.uint32), 'SCALAR', target=34963)
    n = len(rig.names)
    P = np.array(rig.pos) @ C.T
    ibm = np.tile(np.eye(4, dtype=np.float32), (n, 1, 1))
    ibm[:, 3, :3] = -P                                  # column-major translation
    ibma = B.add(ibm.reshape(n, 16), 'MAT4')
    nodes = []
    for i, nm in enumerate(rig.names):
        j = rig.parent[i]
        d = dict(name=nm, translation=[round(float(x), 6) for x in (P[i] - (P[j] if j >= 0 else 0))])
        ch = [k for k in range(n) if rig.parent[k] == i]
        if ch:
            d['children'] = ch
        nodes.append(d)
    nodes.append(dict(name=name, mesh=0, skin=0))
    anims, tcache = [], {}
    for cn, (tracks, dur) in clips.items():
        a = dict(name=cn, channels=[], samplers=[])
        for b, pathn, t, v in tracks:
            key = A32(t).tobytes()
            if key not in tcache:
                tcache[key] = B.add(A32(t), 'SCALAR', minmax=True, shared=True)
            a['samplers'].append(dict(input=tcache[key], output=B.add(A32(v), 'VEC4' if pathn == 'rotation' else 'VEC3', shared=True)))
            a['channels'].append(dict(sampler=len(a['samplers']) - 1, target=dict(node=b, path=pathn)))
        anims.append(a)
    g = dict(asset=dict(version='2.0', generator='sundergate hero kit'), scene=0, scenes=[dict(nodes=[0, n])], nodes=nodes,
             meshes=[dict(name=name, primitives=[dict(attributes=attrs, indices=ind, material=0)])],
             materials=[dict(name='hero', pbrMetallicRoughness=dict(baseColorFactor=[1, 1, 1, 1], metallicFactor=0, roughnessFactor=.7))],
             skins=[dict(joints=list(range(n)), skeleton=0, inverseBindMatrices=ibma)], animations=anims,
             accessors=B.acc, bufferViews=B.views, buffers=[dict(byteLength=len(B.b))])
    while len(B.b) % 4:
        B.b.append(0)
    g['buffers'][0]['byteLength'] = len(B.b)
    js = json.dumps(g, separators=(',', ':')).encode()
    js += b' ' * (-len(js) % 4)
    out = struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(B.b)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(B.b), 0x004E4942) + bytes(B.b)
    with open(path, 'wb') as f:
        f.write(out)
    return len(out), dict(mesh=int(sum(v['byteLength'] for v in B.views[:ind + 1])), anim=int(len(B.b) - sum(v['byteLength'] for v in B.views[:ind + 2])), json=len(js))


def A32(x):
    return np.asarray(x, np.float32)
