"""Turn low-threshold tracks into ball labels. Keeps smooth, long paths and fills short gaps, which is where the old model lost the ball. python t2_label.py SHEET clip..."""
import sys, os, glob, json, pickle, subprocess, cv2, numpy as np
from concurrent.futures import ProcessPoolExecutor
from ball2 import link
D = "D:/pinball-vision-training/train/"; TAG = os.environ.get("TAG", "old"); S = f"out/t2/s_{TAG}/"
def vid(n):
    """The new footage, or one of the original clips."""
    from labels import path
    return D+n+".mkv" if os.path.exists(D+n+".mkv") else path(n)
def smooth(t, L):
    """Per point: distance from a short quadratic fit through its neighbours."""
    f, xy = t[:, 0], t[:, 1:3]; e = np.zeros(len(t))
    for i in range(len(t)):
        a, b = max(0, i-4), min(len(t), i+5); u = f[a:b]-f[i]
        e[i] = np.hypot(*(np.array([np.polyval(np.polyfit(u, xy[a:b, k], 2), 0) for k in (0, 1)])-xy[i])) if b-a > 3 else 9e9
    return e < .06*L
def spots(Z):
    """Places that keep firing without moving: lit inserts, or a ball resting on a flipper. Returns (x, y, separate times, frames)."""
    L = Z["L"]; Q = np.array([q for q in Z["D"] if q[3] > .1]); out = []
    if not len(Q): return out
    c = {}; [c.setdefault((int(q[1]/(.12*L)), int(q[2]/(.12*L))), []).append(q) for q in Q]
    for k in sorted(c, key=lambda k: -len(c[k])):
        if len(c[k]) < 40: break
        x, y = np.median(np.array(c[k])[:, 1:3], 0)
        if any(np.hypot(x-o[0], y-o[1]) < .3*L for o in out): continue
        m = Q[np.hypot(Q[:, 1]-x, Q[:, 2]-y) < .12*L]; out.append((x, y, 1+int((np.diff(np.unique(m[:, 0])) > 60).sum()), len(m)))
    return out
def moving(t, L):
    """Per point: did it travel over the surrounding 6 frames."""
    n = len(t); a, b = np.maximum(np.arange(n)-3, 0), np.minimum(np.arange(n)+3, n-1)
    return np.hypot(*(t[b, 1:3]-t[a, 1:3]).T)/np.maximum(t[b, 0]-t[a, 0], 1) > .035*L
def labels(n):
    """frame -> list of (x, y, kind): sure = old model saw it, weak = below its threshold, gap = filled in, maybe = leave out of the loss."""
    Z = pickle.load(open(f"out/t2/z/{n}.{TAG}.pkl", "rb"))
    if Z is None: return None, {}
    L = Z["L"]; O = {}; H = [q[:2] for q in spots(Z)]; T = link([q for q in Z["D"] if q[3] > .1], L, Z["n"])
    for t in T:
        g = smooth(t, L) & moving(t, L) if len(t) >= 12 else np.zeros(len(t), bool); xy = t[:, 1:3]; span = np.hypot(*np.ptp(xy, 0)); path = np.hypot(*np.diff(xy, axis=0).T).sum()
        ok = len(t) >= 12 and (smooth(t, L).mean() > .7 and g.sum() >= 10) and span > 1.5*L and path < 4*span and np.median(t[:, 3]) > .2 and (t[:, 3] > .4).sum() >= 4
        for i, q in enumerate(t): O.setdefault(int(q[0]), []).append((q[1], q[2], ("sure" if q[3] > .3 else "weak") if ok and g[i] else "still" if ok and q[3] > .35 and not any(np.hypot(q[1]-a, q[2]-b) < .3*L for a, b in H) else "maybe"))
        if not ok: continue
        for i in range(len(t)-1):
            d = int(t[i+1, 0]-t[i, 0])
            if 1 < d <= 5 and g[i] and g[i+1]:
                a, b = max(0, i-3), min(len(t), i+5); u = t[a:b, 0]-t[i, 0]; c = [np.polyfit(u, t[a:b, k], 2) for k in (1, 2)]
                for j in range(1, d): O.setdefault(int(t[i, 0])+j, []).append((np.polyval(c[0], j), np.polyval(c[1], j), "gap"))
    return Z, O
def sheet(n):
    cv2.setNumThreads(1); Z, O = labels(n)
    if Z is None: return n, "no flippers", None, None
    rng = np.random.default_rng(2); A = [(f, *q) for f, v in O.items() for q in v]; c = {k: [a for a in A if a[3] == k] for k in ("sure", "weak", "still", "maybe")}; H = spots(Z); x0, y0, w, h = Z["box"]; w, h = w//2*2, h//2*2; need = {}
    for k, m in (("sure", 4), ("weak", 6), ("still", 4)):
        for i in rng.choice(len(c[k]), min(m, len(c[k])), replace=False) if c[k] else []: need.setdefault(c[k][i][0], []).append((c[k][i][1], c[k][i][2], k))
    D0 = np.array([q[:3] for q in Z["D"] if q[3] > .1]); S = []
    for j, (x, y, e, m) in enumerate(H[:7]):
        f = D0[np.hypot(D0[:, 1]-x, D0[:, 2]-y) < .12*Z["L"]][:, 0]
        for z in (.2, .8): need.setdefault(int(f[int(z*len(f))]), []).append((x, y, (j, z)))
    out = {}; p = subprocess.Popen(["ffmpeg","-v","quiet","-hwaccel","cuda","-threads","2","-i",vid(n),"-vf",f"fps=60,scale=1920:1080,crop={w}:{h}:{x0}:{y0}","-f","rawvideo","-pix_fmt","bgr24","-"], stdout=subprocess.PIPE, bufsize=w*h*6)
    for i in range(max(need, default=-1)+1):
        b = p.stdout.read(w*h*3)
        if len(b) < w*h*3: break
        for x, y, k in need.get(i, []):
            im = cv2.copyMakeBorder(np.frombuffer(b, np.uint8).reshape(h, w, 3), 60, 60, 60, 60, cv2.BORDER_CONSTANT); u, v = int(x-x0)+60, int(y-y0)+60; q = cv2.resize(im[v-44:v+44, u-44:u+44], (120, 120))
            cv2.circle(q, (60, 60), int(.3*Z["L"]*120/88), {"sure": (0, 255, 0), "weak": (0, 255, 255), "still": (255, 0, 255)}.get(k, (255, 255, 255)), 1); out.setdefault(k, []).append(q)
    p.stdout.close(); p.kill(); B = np.zeros((120, 120, 3), np.uint8); a = [q for k in ("sure", "weak", "still") for q in (out.get(k, [])+[B]*6)[:{"sure": 4, "weak": 6, "still": 4}[k]]]; r = np.hstack(a)
    z = np.hstack([q for j in range(7) for q in (out.get((j, .2), [B])[0], out.get((j, .8), [B])[0])])
    for m, t in ((r, n), (z, n+" spots")): cv2.putText(m, t, (3, 13), 0, .42, (0, 0, 0), 3); cv2.putText(m, t, (3, 13), 0, .42, (255, 255, 255), 1)
    for j, (x, y, e, m) in enumerate(H[:7]): cv2.putText(z, f"{j}: {e}x {m}f", (240*j+3, 115), 0, .42, (0, 0, 0), 3); cv2.putText(z, f"{j}: {e}x {m}f", (240*j+3, 115), 0, .42, (0, 255, 255), 1)
    return n, {k: len(v) for k, v in c.items()}, r, z
def save(n):
    if os.path.exists(f"{S}{n}_spots.jpg"): return n, "have"
    n, c, r, z = sheet(n)
    if r is not None: cv2.imwrite(f"{S}{n}_balls.jpg", r); cv2.imwrite(f"{S}{n}_spots.jpg", z)
    return n, c
if __name__ == "__main__":
    os.makedirs(S, exist_ok=True)
    N = sorted(os.path.basename(p)[:-5-len(TAG)] for p in glob.glob(f"out/t2/z/*.{TAG}.pkl")); N = [n for n in N if os.path.exists(vid(n))]
    with ProcessPoolExecutor(4) as ex:
        for n, c in ex.map(save, N): print(n, c, flush=True)
    for k in ("balls", "spots"):
        F = [f"{S}{n}_{k}.jpg" for n in N if os.path.exists(f"{S}{n}_{k}.jpg")]
        for j in range(0, len(F), 10): cv2.imwrite(f"out/t2/{TAG}_{k}{j//10}.jpg", np.vstack([cv2.imread(f) for f in F[j:j+10]]))
