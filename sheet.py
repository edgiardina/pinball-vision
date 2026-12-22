"""Contact sheets: every labelled flipper drawn on a resting frame and a raised frame."""
import sys, glob, os, cv2, numpy as np
from concurrent.futures import ThreadPoolExecutor
from labels import arms_of, path
cv2.setNumThreads(1)
def one(n):
    A = arms_of(n)
    if not A: return None
    P = np.array([q for a in A for q in (a["p"], a["rest"])]); x0 = int(np.clip(P[:,0].mean()-125, 0, 710)); y0 = 250
    c = cv2.VideoCapture(path(n)); fps = c.get(5); R = []
    for want in (False, True):
        ok = np.sum([a["sure"]*(1+(a["st"] == want)) for a in A], 0); ok[:120] = 0; f = int(np.flatnonzero(ok == ok.max())[len(np.flatnonzero(ok == ok.max()))//2])
        c.set(0, f/60*1000); g, im = c.read()
        if not g: im = np.zeros((540, 960, 3), np.uint8)
        im = cv2.resize(cv2.convertScaleAbs(cv2.resize(im, (960, 540)), alpha=1.3, beta=15)[y0:540, x0:x0+250], None, fx=1.5, fy=1.5)
        for a in A:
            t = a["up"] if a["st"][f] else a["rest"]; o = np.array([x0, y0])
            cv2.line(im, tuple(np.int32((a["p"]-o)*1.5)), tuple(np.int32((t-o)*1.5)), (0,255,0) if a["st"][f] else (0,255,255), 1); cv2.circle(im, tuple(np.int32((a["p"]-o)*1.5)), 4, (255,0,255), 1)
        R.append(im)
    r = np.hstack(R); cv2.putText(r, n, (5, 18), 0, .6, (0,0,0), 4); cv2.putText(r, n, (5, 18), 0, .6, (0,255,0), 1); return r
N = [os.path.basename(p)[:-10] for p in sorted(glob.glob("out/*.final.pkl"))]
with ThreadPoolExecutor(6) as ex: I = [i for i in ex.map(one, N) if i is not None]
print(len(I))
for k in range(0, len(I), 14):
    q = I[k:k+14]; q += [q[0]*0]*(14-len(q)); cv2.imwrite(f"out/lbl{k//14}.jpg", np.vstack([np.hstack(q[r:r+2]) for r in range(0, 14, 2)]))
