#!/usr/bin/env python3
"""Order the triangles of N64 .spm meshes for drawing.

    n64/tools/n64_mesh_order.py DIR      (rewrites every .spm below DIR)

Static meshes: the triangles of each buffer are sorted in space, so that
every run of RUN triangles (counted from the start of the buffer) is a compact
patch. The console draws only the runs whose bounding box is on screen
(COpenGLDriver::drawMeshBuffer, N64_CULL_RUN).

All meshes: within a run (skinned meshes: within the buffer) the triangles are
ordered to reuse vertices the graphics library still holds in its 32-entry
cache, and the vertices are renumbered in order of use.

Nothing is added or removed: same triangles, same vertices.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import spm  # noqa: E402

RUN = 32          # COpenGLDriver.cpp N64_CULL_RUN
CACHE = 32        # libdragon VERTEX_CACHE_SIZE


def _spatial(tris, cent):
    if len(tris) <= RUN:
        return tris
    lo = [min(cent[t][a] for t in tris) for a in range(3)]
    hi = [max(cent[t][a] for t in tris) for a in range(3)]
    axis = max(range(3), key=lambda a: hi[a] - lo[a])
    tris = sorted(tris, key=lambda t: cent[t][axis])
    half = max(RUN, (len(tris) // 2 + RUN // 2) // RUN * RUN)
    return _spatial(tris[:half], cent) + _spatial(tris[half:], cent)


def _cache_order(tris, idx):
    """Greedy: next the triangle with most vertices in a FIFO cache."""
    left = list(tris)
    fifo = []
    out = []
    last = ()
    while left:
        best, best_score = 0, -1
        inc = set(fifo)
        for n, t in enumerate(left):
            v = idx[3 * t:3 * t + 3]
            score = 4 * sum(1 for x in v if x in inc) + \
                sum(1 for x in v if x in last)
            if score > best_score:
                best, best_score = n, score
                if score >= 14:
                    break
        t = left.pop(best)
        out.append(t)
        last = idx[3 * t:3 * t + 3]
        for x in last:
            if x not in fifo:
                fifo.append(x)
                if len(fifo) > CACHE:
                    fifo.pop(0)
    return out


def order_buffer(b, static):
    idx = b.indices
    n = len(idx) // 3
    if n < 2:
        return
    tris = list(range(n))
    if static and n > RUN:
        cent = [tuple(sum(b.verts[idx[3 * t + k]]["pos"][a] for k in range(3))
                      for a in range(3)) for t in tris]
        tris = _spatial(tris, cent)
        tris = [t for r in range(0, n, RUN)
                for t in _cache_order(tris[r:r + RUN], idx)]
    elif n <= 4000:
        tris = _cache_order(tris, idx)
    remap = {}
    verts = []
    new_idx = []
    for t in tris:
        for x in idx[3 * t:3 * t + 3]:
            if x not in remap:
                remap[x] = len(verts)
                verts.append(b.verts[x])
            new_idx.append(remap[x])
    # a vertex nothing uses stays, so the vertex count (and with it the width
    # of the indices in the file) is unchanged
    for x in range(len(b.verts)):
        if x not in remap:
            verts.append(b.verts[x])
    b.verts = verts
    b.indices = new_idx


def order_mesh(m):
    for b in m.buffers():
        order_buffer(b, not m.skinned)


def main():
    count = 0
    for root, _d, files in os.walk(sys.argv[1]):
        for fn in files:
            if not fn.lower().endswith(".spm"):
                continue
            p = os.path.join(root, fn)
            data = open(p, "rb").read()
            m = spm.load(data)
            order_mesh(m)
            out = spm.dump(m)
            assert len(out) == len(data), p
            with open(p, "wb") as f:
                f.write(out)
            count += 1
    print("ordered %d meshes" % count)


if __name__ == "__main__":
    main()
