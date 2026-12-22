"""Collect candidate ball examples from the motion tracks: smooth, ball-sized, and seen while the flippers were visible."""
import glob, os, pickle, cv2, numpy as np, gate
from concurrent.futures import ThreadPoolExecutor
from labels import path
cv2.setNumThreads(1); rng = np.random.default_rng(0)
def good(t, L):
    """A ball's path is locally smooth: little jitter around a short quadratic fit."""
    if len(t) < 12: return None
    f, xy = t[:, 0], t[:, 1:3]; e = np.zeros(len(t))
    for i in range(len(t)):
        a, b = max(0, i-4), min(len(t), i+5); u = f[a:b]-f[i]; e[i] = np.hypot(*(np.array([np.polyval(np.polyfit(u, xy[a:b, k], 2), 0) for k in (0, 1)])-xy[i]))
    return e < .05*L
def one(n):
    Z = pickle.load(open(f"out/d3/{n}.pkl", "rb")) if os.path.exists(f"out/d3/{n}.pkl") else None
    if Z is None: return n, []
    C = []
    for t in Z["T"]:
        g = good(t, Z["L"])
        if g is None or g.mean() < .6 or np.hypot(*np.ptp(t[:, 1:3], 0)) < 1.5*Z["L"]: continue
        if gate.visible(n, t[len(t)//2, 0]/60, Z["pair"]) < .6: continue
        C += [(int(q[0]), q[1], q[2], q[3], Z["L"]) for q in t[g]]
    if not C: return n, []
    pick = [C[i] for i in sorted(rng.choice(len(C), min(8, len(C)), replace=False))]; c = cv2.VideoCapture(path(n)); T = []
    for f, x, y, a, L in pick:
        c.set(0, f/60*1000); ok, im = c.read()
        if not ok: continue
        im = cv2.copyMakeBorder(cv2.resize(im, (1920, 1080)), 80, 80, 80, 80, cv2.BORDER_CONSTANT); x, y = int(x)+80, int(y)+80; k = im[y-70:y+70, x-70:x+70].copy(); cv2.circle(k, (70, 70), int(.3*L), (0,255,0), 1); T.append(cv2.resize(k, (110, 110)))
    T = (T+[np.zeros((110, 110, 3), np.uint8)]*8)[:8]; r = np.hstack(T); cv2.putText(r, f"{n} {len(C)}", (3, 12), 0, .42, (0,0,0), 3); cv2.putText(r, f"{n} {len(C)}", (3, 12), 0, .42, (0,255,255), 1); return n, (len(C), r)
N = sorted(os.path.basename(p)[:-4] for p in glob.glob("out/d3/*.pkl"))
with ThreadPoolExecutor(6) as ex: R = [(n, r) for n, r in ex.map(one, N) if len(r)]
print(len(R), "clips,", sum(r[0] for _, r in R), "ball positions"); I = [r[1] for _, r in R]
if len(I) % 2: I.append(I[0]*0)
h = len(I)//2; cv2.imwrite("out/balls.jpg", np.vstack([np.hstack([I[i], I[i+h]]) for i in range(h)]))
