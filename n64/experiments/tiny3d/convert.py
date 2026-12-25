#!/usr/bin/env python3
# Turn a capture log ("CAP ..." lines) into frame.bin for the test ROM.
import sys, struct
tex, draws, amb, cur, last = {}, [], None, None, None
def flush_tex(): pass
for line in open(sys.argv[1], 'rb'):
    i = line.find(b'CAP ')
    if i < 0: continue
    p = line[i + 4:].decode('ascii', 'replace').split()
    k = p[0]
    if k == 'T':
        last = tex.setdefault(int(p[1]), {'wrap': (int(p[3]), int(p[4])), 'S': bytearray()})
    elif k == 'S': last['S'] += bytes.fromhex(p[1])
    elif k == 'D':
        cur = {'tex': int(p[1]), 'flags': int(p[2]), 'nv': int(p[3]), 'ni': int(p[4]),
               'type': int(p[5]), 'W': bytearray(), 'V': bytearray(), 'P': bytearray(),
               'X': bytearray(), 'I': bytearray()}
        draws.append(cur)
    elif k in ('W', 'V', 'P', 'X', 'I'): cur[k] += bytes.fromhex(p[1])
    elif k == 'A':
        rgb = [float(x) for x in p[1:4]]
        if 0 < rgb[0] < 1: amb = rgb
    elif k == 'END': break
names = list(tex)
out = bytearray(struct.pack('>4sII3f', b'STKF', len(names), len(draws), *amb))
def pad():
    while len(out) % 16: out.append(0)
pad()
for n in names:
    t = tex[n]
    out += struct.pack('>IHH', len(t['S']), *t['wrap']); pad(); out += t['S']; pad()
for d in draws:
    assert len(d['X']) == d['nv'] * 36 and len(d['I']) == d['ni'] * 2, d['nv']
    t = names.index(d['tex']) if d['flags'] & 1 else -1
    out += struct.pack('>iIIII', t, d['flags'], d['type'], d['nv'], d['ni']); pad()
    out += d['W'] + d['V'] + d['P']; pad()
    out += d['X']; pad(); out += d['I']; pad()
open(sys.argv[2], 'wb').write(out)
print('textures', len(names), 'draws', len(draws), 'tris', sum(d['ni'] for d in draws) // 3,
      'ambient', amb, 'bytes', len(out))
