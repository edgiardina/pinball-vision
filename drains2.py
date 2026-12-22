"""Decide drains from the trained ball tracks: the ball went through a gap or down an outlane, and play stopped."""
import numpy as np
from ball import chain, passage, FPS
UNDER = .1
QUALITY = .28     # mean score times the share of frames the ball was seen in, over the last 40 frames
def drains(Z, quiet=4.0):
    left, right = chain(Z); L = Z["L"]; tipy = max(left[-1][1][1], right[0][1][1]); ox0, ox1 = left[0][0], right[-1][0]; out = []
    above = np.sort(np.concatenate([t[t[:, 2] < tipy-.3*L][:, 0] for t in Z["T"]] or [np.zeros(0)]))
    for t in sorted(Z["T"], key=lambda t: t[-1][0]):
        e, x, y = t[-1][:3]
        if e+quiet*FPS > Z["n"] or not (ox0[0]-1.6*L < x < ox1[0]+1.6*L) or y < t[:, 2].min()+.5*L: continue
        if ((above > e+6) & (above < e+quiet*FPS)).any(): continue
        w = t[t[:, 0] > e-40]
        if w[:, 3].mean()*len(w)/(e-w[0, 0]+1) < QUALITY: continue
        side, d = passage(t, Z)
        if side and "outlane" not in side:
            if y < tipy+.08*L: continue                      # has to come out below the tips, a held ball doesn't
        else:
            # outlane: last seen outside the outer pivot and level with it or lower, or already round and under the flipper
            i = np.flatnonzero((t[:, 1] < ox0[0]-.1*L) & (t[:, 2] > ox0[1]-1.2*L)); j = np.flatnonzero((t[:, 1] > ox1[0]+.1*L) & (t[:, 2] > ox1[1]-1.2*L)); low = y > (ox0[1] if x < (ox0[0]+ox1[0])/2 else ox1[1])-.15*L
            if d[-1] < UNDER*L: continue                     # an inlane ball stops on the flipper, an outlane ball ends up under it
            if not low or not (len(i) or len(j)): continue
            side = "left outlane" if len(i) > len(j) else "right outlane"
        if out and e-out[-1]["f"] < quiet*FPS: out.pop()
        out.append(dict(f=e, t=t, side=side))
    return out
