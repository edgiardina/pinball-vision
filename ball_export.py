"""Cut three-frame ball examples (now, 2 and 4 frames ago, so it can run live) plus blocked-view counter-examples."""
import os, glob, pickle, subprocess, cv2, numpy as np, gate
from concurrent.futures import ProcessPoolExecutor
from balls_pick import good
from labels import path
S = 400
def one(n, k=130):
    cv2.setNumThreads(1); rng = np.random.default_rng(0); Z = pickle.load(open(f"out/d3/{n}.pkl", "rb")); L = Z["L"]; P, X, N = {}, {}, []
    for t in Z["T"]:
        g = good(t, L); ok = g is not None and g.mean() >= .6 and np.hypot(*np.ptp(t[:, 1:3], 0)) >= 1.5*L; v = gate.visible(n, t[len(t)//2, 0]/60, Z["pair"])
        for i, q in enumerate(t): (P if ok and v >= .6 and g[i] else X).setdefault(int(q[0]), []).append((q[1], q[2]))
        if v < .3: N += [(int(q[0]), q[1], q[2]) for q in t[::4]]
    pos = [(f, *p[rng.integers(len(p))]) for f, p in P.items() if f > 5]; want = {}
    for f, x, y in [pos[i] for i in rng.choice(len(pos), min(k, len(pos)), replace=False)] if pos else []: want.setdefault(f, []).append((x, y, 1))
    for f, x, y in [N[i] for i in rng.choice(len(N), min(25, len(N)), replace=False)] if N else []: f > 5 and want.setdefault(f, []).append((x, y, 0))
    if not want: return n, []
    x0, y0, w, h = Z["box"]; x0, y0, x1, y1 = max(0, x0-150)//2*2, max(0, y0-150)//2*2, min(1920, x0+w+150)//2*2, min(1080, y0+h+150)//2*2; w, h = x1-x0, y1-y0; out = []; buf = []
    p = subprocess.Popen(["ffmpeg","-v","quiet","-threads","2","-i",path(n),"-vf",f"fps=60,scale=1920:1080,crop={w}:{h}:{x0}:{y0}","-frames:v",str(max(want)+1),"-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE, bufsize=w*h*6)
    for i in range(max(want)+1):
        b = p.stdout.read(w*h*3)
        if len(b) < w*h*3: break
        buf.append(b); buf = buf[-5:]
        for x, y, lab in want.get(i, []):
            cx = int(np.clip(x-x0+rng.integers(-130, 131)-S//2, 0, max(0, w-S))); cy = int(np.clip(y-y0+rng.integers(-130, 131)-S//2, 0, max(0, h-S)))
            J = [cv2.imencode(".jpg", np.frombuffer(q, np.uint8).reshape(h, w, 3)[cy:cy+S, cx:cx+S], [1, 93])[1] for q in (buf[-1], buf[-3], buf[0])]
            f = lambda D: np.array([(a-x0-cx, c-y0-cy) for a, c in D.get(i, [])], np.float32).reshape(-1, 2)
            out.append((J, f(P) if lab else np.zeros((0, 2), np.float32), f(X) if lab else np.zeros((0, 2), np.float32), L))
    p.stdout.close(); p.kill(); return n, out
if __name__ == "__main__":
    N = sorted(os.path.basename(p)[:-4] for p in glob.glob("out/d3/*.pkl"))
    with ProcessPoolExecutor(6) as ex: D = {n: o for n, o in ex.map(one, N) if o}
    pickle.dump(D, open("out/balltrain.pkl", "wb")); print(len(D), "clips", sum(map(len, D.values())), "samples,", sum(len(s[1]) == 0 for o in D.values() for s in o), "counter-examples,", os.path.getsize("out/balltrain.pkl")//2**20, "MB")
