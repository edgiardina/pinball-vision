"""Find flippers by behaviour only: a rigid arm that keeps swinging between the same two angles.

No layout, flipper count, region or game name is assumed.
"""
import subprocess, sys, pickle, pathlib, cv2, numpy as np
cv2.setNumThreads(1)
W, H = 960, 540

PAD = 40
def frames(path, fps=30, t0=0, dur=None):
    """Yields (brightness, blue) pairs, square-rooted so dark scenes count, padded so edges aren't blind spots."""
    lut = np.clip(16*np.sqrt(np.arange(256)), 0, 255).astype(np.uint8)
    for f in raw(path, fps, t0, dur):
        yield [cv2.copyMakeBorder(lut[c], PAD, PAD, PAD, PAD, cv2.BORDER_REPLICATE) for c in (cv2.cvtColor(f, cv2.COLOR_BGR2GRAY), f[:, :, 0])]

def raw(path, fps, t0, dur):
    a = ["ffmpeg","-v","quiet","-threads","2"]+(["-ss",str(t0)] if t0 else [])+(["-t",str(dur)] if dur else [])
    p = subprocess.Popen(a+["-i",path,"-vf",f"fps={fps},scale={W}:{H}:flags=area,format=bgr24","-f","rawvideo","-"], stdout=subprocess.PIPE, bufsize=W*H*12)
    while True:
        b = p.stdout.read(W*H*3)
        if len(b) < W*H*3: break
        yield np.frombuffer(b, np.uint8).reshape(H, W, 3)
    p.wait()

R = 40   # half window around an event, px at 960x540
R = 40
def events(path, fps=30, gap=2, thr=16, dur=None):
    """Localised changes with both a brighter and a darker part, per channel, i.e. something moved."""
    buf, ev, keep = [], ([], []), []; K = np.ones((3, 3), np.uint8)
    for i, f in enumerate(frames(path, fps, dur=dur)):
        g = [cv2.GaussianBlur(c, (3, 3), 0) for c in f]; buf.append(g)
        if i % 60 == 0: keep.append(f[0][PAD:-PAD, PAD:-PAD])
        if len(buf) <= gap: continue
        o = buf.pop(0)
        for ch in (0, 1):
            m = cv2.morphologyEx(cv2.threshold(cv2.absdiff(g[ch], o[ch]), thr, 1, cv2.THRESH_BINARY)[1], cv2.MORPH_CLOSE, K)
            n, l, s, c = cv2.connectedComponentsWithStats(m, connectivity=8)
            if n > 500: continue                       # scene cut or full-field flash
            big = np.maximum(s[:, 2], s[:, 3]); ok = (s[:, 4] >= 40) & (s[:, 4] < 2200) & (big >= 11) & (big <= 78); ok[0] = False
            for k in np.flatnonzero(ok):
                x, y, w, h, a = s[k]; cx, cy = int(x+w/2), int(y+h/2)
                if not (R <= cx < W+2*PAD-R and R <= cy < H+2*PAD-R): continue
                d = g[ch][cy-R:cy+R, cx-R:cx+R].astype(np.int16)-o[ch][cy-R:cy+R, cx-R:cx+R]
                v = np.where(l[cy-R:cy+R, cx-R:cx+R] == k, d, 0); p, q = v[v > thr].sum(), -v[v < -thr].sum()
                if min(p, q) >= .2*max(p, q): ev[ch].append((i, cx, cy, np.clip(d, -127, 127).astype(np.int8)))
    return ev, np.array(keep)

def cluster(ev, sim=.6):
    """Group events whose signed change repeats at the same place, in either direction."""
    C, last, XY = [], 0, np.zeros((0, 2), int)
    for i, x, y, p in ev:
        if i-last > 300:                                      # forget one-offs so long videos stay fast
            C = [c for c in C if len(c["ev"]) > 2 or i-c["ev"][-1][0] < 900]; last = i; XY = np.array([(c["x"], c["y"]) for c in C], int).reshape(-1, 2)
        p = p.astype(np.float32); pn = float(np.linalg.norm(p)); best = None
        for j in np.flatnonzero((abs(XY[:, 0]-x) <= 12) & (abs(XY[:, 1]-y) <= 12)):
            c = C[j]; dx, dy = x-c["x"], y-c["y"]
            a = c["T"][max(0,dy):2*R+min(0,dy), max(0,dx):2*R+min(0,dx)]; b = p[max(0,-dy):2*R+min(0,-dy), max(0,-dx):2*R+min(0,-dx)]
            r = float(np.vdot(a, b)/(np.sqrt(np.vdot(a, a)*np.vdot(b, b))+1e-6))
            if best is None or abs(r) > abs(best[0]): best = (r, c, dx, dy)
        if best and abs(best[0]) > sim:
            r, c, dx, dy = best; s = np.sign(r); c["ev"].append((i, int(s)))
            sh = cv2.warpAffine(p, np.float32([[1,0,dx],[0,1,dy]]), (2*R, 2*R)); c["T"] += (s*sh/pn*np.linalg.norm(c["T"])-c["T"])/min(len(c["ev"]), 12)
        else: C.append(dict(x=x, y=y, T=p.copy(), ev=[(i, 1)])); XY = np.vstack([XY, [[x, y]]])
    out = []
    for c in C:
        s = np.array([e[1] for e in c["ev"]])
        if min((s > 0).sum(), (s < 0).sum()) >= 3: out.append(c)
    return sorted(out, key=lambda c: -len(c["ev"]))
