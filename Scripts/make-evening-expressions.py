"""Author sparse facial and hand morphs from the resident's original CC0 hm08 topology."""
import argparse
import hashlib
from collections import defaultdict
from pathlib import Path

import numpy as np


def smooth(a, b, x):
    t = np.clip((x-a)/(b-a), 0., 1.)
    return t*t*(3.-2.*t)


def normalized(v):
    return v / np.linalg.norm(v)


def hand_pose(point, chains):
    # Assign the surface to its nearest digit, including both nail and palm surfaces.
    distances = []
    for chain in chains:
        directions = np.diff(chain, axis=0)
        along = np.clip(np.sum((point-chain[:-1])*directions, axis=1)
                        / np.sum(directions*directions, axis=1), 0., 1.)
        distances.append(np.min(np.linalg.norm(point-chain[:-1]-along[:, None]*directions, axis=1)))
    finger = int(np.argmin(distances))
    if distances[finger] > .26:
        return np.zeros(3)
    chain = chains[finger]
    axis = normalized(chains[4][0]-chains[1][0]) if finger else normalized(np.array([.1, 1., -.1]))
    inward = np.array([-1., 0., 0.]) if finger else np.array([1., 0., 0.])
    if np.dot(np.cross(axis, chain[-1]-chain[0]), inward) < 0:
        axis = -axis
    moved = point.copy()
    # Turn each phalanx about its own joint. The outer fingers wrap further than the index.
    angles = (9., 13., 8.) if finger == 0 else (10.+finger, 19.+3.*finger, 12.+finger)
    for i in (2, 1, 0):
        distal = normalized(chain[i+1]-chain[i])
        angle = np.deg2rad(angles[i])*smooth(-.065, .075, np.dot(point-chain[i], distal))
        r = moved-chain[i]
        moved = chain[i]+r*np.cos(angle)+np.cross(axis, r)*np.sin(angle)+axis*np.dot(axis, r)*(1.-np.cos(angle))
    return moved-point


def main(base, output):
    if hashlib.sha256(base.read_bytes()).hexdigest() != '8e761e6624b8f54536409135d1636da63b32486a90d4897f84e121d144f6fb4c':
        raise ValueError('Use the original hm08 OBJ listed in RESIDENT-SKIN.md')
    vertices, uvs, charts, helpers = [], [], defaultdict(set), defaultdict(set)
    eye_charts = defaultdict(set)
    group = ''
    for line in base.read_text().splitlines():
        s = line.split()
        if not s:
            continue
        if s[0] == 'v':
            vertices.append([float(x) for x in s[1:4]])
        elif s[0] == 'vt':
            uvs.append([float(x) for x in s[1:3]])
        elif s[0] == 'g':
            group = s[1]
        elif s[0] == 'f' and (group in ('body', 'helper-l-eye', 'helper-r-eye') or group.startswith('joint-l-finger')):
            for corner in s[1:]:
                v, uv = [int(n)-1 for n in corner.split('/')[:2]]
                if group == 'body':
                    charts[v].add(uv)
                elif group.startswith('helper-'):
                    eye_charts[v].add(uv)
                    helpers[group].add(v)
                else:
                    helpers[group].add(v)
    vertices = np.asarray(vertices)
    chains = [[vertices[sorted(helpers[f'joint-l-finger-{f}-{j}'])].mean(axis=0)
               for j in range(1, 5)] for f in range(1, 6)]
    chains = np.asarray(chains)
    with output.open('w') as out:
        eye_pivots = {key: vertices[sorted(helpers[key])].mean(axis=0) for key in ('helper-l-eye','helper-r-eye')}
        for v, indices in sorted({**charts, **eye_charts}.items()):
            point = vertices[v]
            x, y, z = point
            side = abs(x)
            ds = {}
            # Slide the lids forward around the cornea. Keep the eye corners pinned.
            if .065 < side < .57 and 6.99 < y < 7.64 and z > 1.30:
                across = (side-.313)/.248
                opening = max(0., 1.-across*across)
                edge = 7.296+.045*(side-.313)
                upper = smooth(edge-.018, edge+.02, y)
                descent = .171*np.exp(-((y-(edge+.090))/.121)**2)
                ascent = .048*np.exp(-((y-(edge-.075))/.093)**2)
                dz = opening*(ascent*(1.-upper)-descent*upper)*smooth(1.30,1.49,z)
                ds['EveningBlink'] = np.array([0., dz, abs(dz)*.24])
            if side < .78 and 6.22 < y < 6.98 and z > 1.09:
                corner = np.exp(-((side-.317)/.22)**2-((y-6.575)/.18)**2)*smooth(1.09,1.29,z)
                ds['EveningSmile'] = corner*np.array([np.sign(x)*.068, .080, -.024])
            if side > 3.65 and .95 < y < 2.65 and z > 1.45:
                mirror = np.array([np.sign(x), 1., 1.])
                ds['EveningHandL' if x > 0 else 'EveningHandR'] = hand_pose(point*mirror, chains)*mirror
            if v in eye_charts:
                ds.clear()
                pivot = eye_pivots['helper-l-eye' if x > 0 else 'helper-r-eye']
                rx, _, rz = point-pivot
                for name, degrees in [('EveningGazeL', 17.), ('EveningGazeR', -17.)]:
                    angle = np.deg2rad(degrees)
                    ds[name] = np.array([rx*(np.cos(angle)-1.)+rz*np.sin(angle), 0.,
                                         rz*(np.cos(angle)-1.)-rx*np.sin(angle)])
            for name, delta in ds.items():
                if np.linalg.norm(delta) < .002:
                    continue
                # UE imports glTF X,Z,Y in centimetres. Match UV seams independently.
                pos = (point+[0., 8.17, 0.])[[0,2,1]]*10.2
                movement = delta[[0,2,1]]*10.2
                for index in sorted(indices):
                    u, t = uvs[index]
                    numbers = [u, 1.-t, *pos, *movement]
                    out.write(name+' '+ ' '.join(f'{val:.7f}' for val in numbers)+'\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base_obj', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    main(args.base_obj, args.output)
