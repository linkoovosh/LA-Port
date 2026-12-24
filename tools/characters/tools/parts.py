"""Bring every part of a character onto the one skeleton it is imported with.

A helmet that hangs on the head bone, glasses that only lie in the right place, hair with an armature of its own: in
a viewer they all belong to the figure, so they do here. A floor, a backdrop or a second figure beside it does not.

Everything goes through the scene as it stands: part -> scene -> back through the bones it follows -> bind space.
"""
import numpy as np
from scipy.spatial import cKDTree

from tools.custom_rig import require, pick, unpack, key


def worlds(j, parent):
    """Every node's place in the scene."""
    from tools.auto_rig import node_matrix
    done = {}
    for i in range(len(j['nodes'])):
        line = []
        k = i
        while k is not None and k not in done:
            require(len(line) < 1024, 'cycle in skeleton')
            line.append(k)
            k = parent.get(k)
        world = done[k] if k is not None else np.eye(4)
        for k in reversed(line):
            world = world @ node_matrix(j['nodes'][k])
            done[k] = world
    return done


def influences(j, b, a, n):
    """The skin of one primitive as joint numbers and weights, whatever number of sets it has."""
    idx, wt = [], []
    for k in range(4):
        if 'JOINTS_%d' % k in a and 'WEIGHTS_%d' % k in a:
            i = unpack(j, b, a['JOINTS_%d' % k], 'VEC4')
            w = unpack(j, b, a['WEIGHTS_%d' % k], 'VEC4').astype(float)
            require(len(i) == len(w) == n and i.dtype.kind == 'u' and (w >= 0).all(), 'invalid skin weights')
            idx.append(i.astype(int))
            wt.append(w)
    require(idx, 'expected 4 or 8 weights')
    return np.hstack(idx), np.hstack(wt)


class Body:
    """The main skeleton in the scene and in its bind space."""

    def __init__(self, j, b, graph, main, nodes, mats, groups):
        self.j, self.b = j, b
        self.parent, self.active = graph[1], graph[2]
        self.main, self.nodes, self.groups = main, list(nodes), np.asarray(groups)
        self.order = {n: i for i, n in enumerate(self.nodes)}
        self.world = worlds(j, self.parent)
        self.skin = np.stack([self.world[n] @ m for n, m in zip(self.nodes, mats)])
        self.at = np.stack([self.world[n][:3, 3] for n in self.nodes])
        self.names = [key(str(j['nodes'][n].get('name') or '')) for n in self.nodes]
        self.links = {}
        self.cloud = None
        self.dropped = []
        self.joined = []

    def points(self):
        """The skinned body in the scene: places, joint numbers and weights."""
        if self.cloud is None:
            place, idx, wt = [], [], []
            for i in sorted(self.active):
                node = self.j['nodes'][i]
                if 'mesh' not in node or node.get('skin') != self.main:
                    continue
                for m in pick(self.j['meshes'], node['mesh'])['primitives']:
                    a = m['attributes']
                    if 'JOINTS_0' not in a or 'WEIGHTS_0' not in a:
                        continue
                    pos = unpack(self.j, self.b, a['POSITION'], 'VEC3').astype(float)
                    k, w = influences(self.j, self.b, a, len(pos))
                    require(k.max() < len(self.nodes), 'invalid skin weights')
                    best = np.argsort(-w, axis=1)[:, :4]
                    k, w = np.take_along_axis(k, best, 1), np.take_along_axis(w, best, 1)
                    good = w.sum(1) > 1e-6
                    place.append(pos[good])
                    idx.append(k[good])
                    wt.append(w[good] / w[good].sum(1, keepdims=True))
            require(place, 'unskinned mesh: bind all objects to one armature')
            pos, idx, wt = np.vstack(place), np.vstack(idx), np.vstack(wt)
            step = max(1, len(pos) // 60000)
            pos, idx, wt = pos[::step], idx[::step], wt[::step]
            A = np.einsum('ij,ijkl->ikl', wt, self.skin[idx])
            scene = np.einsum('ikl,il->ik', A[:, :3, :3], pos) + A[:, :3, 3]
            self.cloud = scene, idx, wt, cKDTree(scene), pos
        return self.cloud

    def back(self, scene, idx, wt):
        """Scene points into bind space, through the bones they follow."""
        A = np.einsum('ij,ijkl->ikl', wt, self.skin[idx])
        det = np.linalg.det(A[:, :3, :3])
        require((abs(det) > 1e-18).all(), 'invalid bind matrices')
        return np.linalg.solve(A[:, :3, :3], (scene - A[:, :3, 3])[:, :, None])[:, :, 0]

    def above(self, node):
        """The nearest joint of the main skeleton above a node."""
        seen = 0
        while node is not None and seen < 1024:
            if node in self.order:
                return self.order[node]
            node = self.parent.get(node)
            seen += 1
        return None

    def link(self, skin):
        """Which main joint each joint of another armature follows: the same one, one of that name, or the nearest."""
        if skin not in self.links:
            ids = pick(self.j['skins'], skin)['joints']
            out = []
            for n in ids:
                k = self.order.get(n)
                walk = n
                while k is None and walk is not None:
                    title = key(str(self.j['nodes'][walk].get('name') or ''))
                    k = self.names.index(title) if title and title in self.names else None
                    walk = self.parent.get(walk)
                if k is None:
                    k = self.above(n)
                if k is None:
                    k = int(np.argmin(np.linalg.norm(self.at - self.world[n][:3, 3], axis=1)))
                out.append(k)
            self.links[skin] = np.array(out)
        return self.links[skin]

    def scenery(self, scene, tied=False):
        """Not part of the figure: far bigger, beside it, under its feet, or a flat sheet as large as the body.
        What hangs on one of the body's own bones (`tied`) can only be too big."""
        body = np.vstack([self.points()[0]] + [self.at[i:i + 1] for i, g in enumerate(self.groups) if g is not None])
        lo, hi = body.min(0), body.max(0)
        tall = float((hi - lo).max())
        a, z = scene.min(0), scene.max(0)
        size = z - a
        if np.linalg.norm(size) > 1.6 * np.linalg.norm(hi - lo):
            return True
        if tied:
            return False
        centre = (a + z) / 2
        if (centre < lo - .15 * tall).any() or (centre > hi + .15 * tall).any():
            return True
        big = np.sort(size)
        if big[0] < .02 * tall and big[1] > .5 * tall:
            return True
        hips, head = (np.flatnonzero(self.groups == g) for g in (0, 4))
        if len(hips) and len(head):
            up = self.at[head[0]] - self.at[hips[0]]
            k = int(np.argmax(abs(up)))
            if up[k] > 0 and z[k] < lo[k] + .02 * tall or up[k] < 0 and a[k] > hi[k] - .02 * tall:
                return True
        return False

    def bring(self, node_id, meshes, name):
        """One mesh node as bind-space points with joint numbers and weights per primitive, or None for scenery."""
        node = self.j['nodes'][node_id]
        out = []
        tied = False
        if 'skin' in node:
            skin = pick(self.j['skins'], node['skin'])
            from tools.custom_rig import bind_matrices
            mats = np.stack([self.world[n] @ m for n, m in zip(skin['joints'], bind_matrices(self.j, self.b, skin))])
            link = self.link(node['skin'])
            for pos, a in meshes:
                k, w = influences(self.j, self.b, a, len(pos))
                require(k.max() < len(link), 'invalid skin weights')
                total = w.sum(1, keepdims=True)
                w = np.where(total > 1e-6, w / np.maximum(total, 1e-6), np.eye(w.shape[1])[0])
                A = np.einsum('ij,ijkl->ikl', w, mats[k])
                out.append((np.einsum('ikl,il->ik', A[:, :3, :3], pos) + A[:, :3, 3], link[k], w))
        else:
            M = self.world[node_id]
            joint = self.above(node_id)
            scene = [(pos @ M[:3, :3].T + M[:3, 3]) for pos, _ in meshes]
            whole = np.vstack(scene)
            tied = joint is not None
            if tied:
                rows = [(p, np.full((len(p), 1), joint), np.ones((len(p), 1))) for p in scene]
            else:
                cloud, idx, wt, tree, _ = self.points()
                tall = float(np.ptp(cloud, axis=0).max())
                if np.linalg.norm(np.ptp(whole, axis=0)) < .45 * tall:
                    # Small things follow one bone as a whole: the one most of the skin next to them follows.
                    _, near = tree.query(whole[::max(1, len(whole) // 4000)])
                    load = np.zeros(len(self.nodes))
                    np.add.at(load, idx[near], wt[near])
                    joint = int(np.argmax(load))
                    rows = [(p, np.full((len(p), 1), joint), np.ones((len(p), 1))) for p in scene]
                else:
                    rows = []
                    for p in scene:
                        _, near = tree.query(p)
                        rows.append((p, idx[near], wt[near]))
            out = rows
        whole = np.vstack([r[0] for r in out])
        if self.scenery(whole, tied):
            self.dropped.append(name)
            return None
        self.joined.append(name)
        return [(self.back(p, k, w), k, w) for p, k, w in out]
