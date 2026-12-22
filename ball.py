"""Track the ball around the discovered flippers and say how it got past them. No per-game input."""
import sys, pickle, subprocess, json, cv2, numpy as np
cv2.setNumThreads(2)
FPS = 60

def geometry(B):
    """Lowest left/right flipper pair, in full-res pixels, from the discovery output."""
    A = [dict(a, up=None) for g in B for a in g]; y = lambda a: a["py"]
    pts = []
    for a in A:
        ends = [np.array([a["px"]+a["L"]*np.cos(a[k]), a["py"]+a["L"]*np.sin(a[k])]) for k in "ab"]
        low = max(ends, key=lambda e: e[1]); pts.append((np.array([a["px"], a["py"]])*2, low*2, a["L"]*2))
    best = None
    for i, p in enumerate(pts):
        for j, q in enumerate(pts):
            # a facing pair: left arm points right, right arm points left, at similar height
            if p[0][0] < q[0][0] and p[1][0] > p[0][0] and q[1][0] < q[0][0] and abs(p[0][1]-q[0][1]) < 1.2*max(p[2], q[2]) and p[1][0] < q[1][0]+.3*q[2]:
                s = p[0][1]+q[0][1]
                if best is None or s > best[0]: best = (s, p, q)
    return best and best[1:], pts

def track(n, dur=None):
    B = [[dict(px=f["p"][0], py=f["p"][1], L=f["L"], a=f["a"][0], b=f["a"][1]) for f in pickle.load(open("out/r3/flips.pkl", "rb"))[n]]]; pair, pts = geometry(B)
    if not pair: return None
    (lp, lt, L1), (rp, rt, L2) = pair; L = max(L1, L2)
    x0 = int(max(0, min(p[0][0] for p in pts if abs(p[0][1]-lp[1]) < 2*L)-1.7*L)); x1 = int(min(1920, max(p[0][0] for p in pts if abs(p[0][1]-lp[1]) < 2*L)+1.7*L))
    y0 = int(max(0, min(lp[1], rp[1])-3.2*L)); y1 = int(min(1080, max(lt[1], rt[1])+1.6*L)); w, h = (x1-x0)//2*2, (y1-y0)//2*2
    cmd = ["ffmpeg","-v","quiet","-threads","3"]+(["-t",str(dur)] if dur else [])+["-i",f"{'data_new' if n.startswith('new_') else 'data'}/{n}.mkv","-vf",f"fps={FPS},scale=1920:1080,crop={w}:{h}:{x0}:{y0},format=gray","-f","rawvideo","-"]
    b = subprocess.run(cmd, stdout=subprocess.PIPE).stdout; F = np.frombuffer(b, np.uint8)[:len(b)//(w*h)*w*h].reshape(-1, h, w)
    d0, d1 = .22*L, .75*L; D = []; k = 3
    for i in range(k, len(F)-k):
        c = cv2.min(cv2.absdiff(F[i], F[i-k]), cv2.absdiff(F[i], F[i+k])); m = cv2.morphologyEx((cv2.GaussianBlur(c, (3,3), 0) > 20).astype(np.uint8), cv2.MORPH_CLOSE, np.ones((5,5), np.uint8))
        nn, l, s, ce = cv2.connectedComponentsWithStats(m)
        if nn > 60: continue
        for j in range(1, nn):
            bw, bh, a = s[j, 2], s[j, 3], s[j, 4]
            if d0 <= max(bw, bh) <= 1.7*d1 and min(bw, bh) >= .6*d0 and min(bw, bh) <= d1 and a > .35*bw*bh: D.append((i, ce[j][0]+x0, ce[j][1]+y0, a))
    # link detections into tracks with a constant-velocity guess
    T, live, by = [], [], {}
    for q in D: by.setdefault(q[0], []).append(q)
    for i in range(len(F)):
        c = by.get(i, []); used = set()
        for t in sorted(live, key=lambda t: -len(t)):
            g = i-t[-1][0]; v = np.zeros(2)
            if len(t) > 1: v = (np.array(t[-1][1:3])-t[-2][1:3])/(t[-1][0]-t[-2][0])
            p = np.array(t[-1][1:3])+v*g; best = None
            for u, q in enumerate(c):
                r = np.hypot(q[1]-p[0], q[2]-p[1]); lim = .45*L+.5*np.hypot(*v)*g
                if u not in used and r < lim and (best is None or r < best[0]): best = (r, u)
            if best: used.add(best[1]); t.append(c[best[1]])
        live = [t for t in live if i-t[-1][0] < 8]
        for u, q in enumerate(c):
            if u not in used: t = [q]; live.append(t); T.append(t)
    T = [np.array(t) for t in T if len(t) >= 5 and np.hypot(*(np.ptp(np.array(t)[:, 1:3], 0))) > .8*L]
    return dict(T=T, pair=pair, pts=pts, L=L, box=(x0, y0, w, h), n=len(F), F=F)

def chain(Z):
    """The lower flippers as a left-to-right barrier: outer pivot ... tip | centre gap | tip ... outer pivot."""
    (lp, lt, _), (rp, rt, _) = Z["pair"]; L = Z["L"]; left, right = [(lp, lt)], [(rp, rt)]
    for p, t, _ in Z["pts"]:
        # another flipper continues the chain if its tip is next to the outermost pivot so far
        if t[0] > p[0] and p[0] < left[0][0][0]-.3*L and np.hypot(*(t-left[0][0])) < 1.1*L: left.insert(0, (p, t))
        if t[0] < p[0] and p[0] > right[-1][0][0]+.3*L and np.hypot(*(t-right[-1][0])) < 1.1*L: right.append((p, t))
    return left, right

def passage(t, Z):
    """Last time the track went down through the barrier, and through which gap."""
    left, right = chain(Z); L = Z["L"]; m = .2*L
    V = [q for f in left for q in f]+[q for f in right for q in (f[1], f[0])]
    V = sorted(V, key=lambda q: q[0]); X = [q[0] for q in V]; Y = [q[1] for q in V]
    d = t[:, 2]-np.interp(t[:, 1], X, Y); k = np.flatnonzero((d[:-1] <= 0) & (d[1:] > 0))
    if not len(k): return None, d
    x = t[k[-1], 1]+(t[k[-1]+1, 1]-t[k[-1], 1])*(-d[k[-1]])/(d[k[-1]+1]-d[k[-1]]+1e-9)
    if x < left[0][0][0]+m*.5: return "left outlane", d
    if x > right[-1][0][0]-m*.5: return "right outlane", d
    if left[-1][1][0]-1.5*m < x < right[0][1][0]+1.5*m: return "center", d
    for side, F in (("left", left), ("right", right)):
        for f, g in zip(F, F[1:]):
            lo, hi = (f[1][0], g[0][0]) if side == "left" else (f[0][0], g[1][0])
            if min(lo, hi)-2*m < x < max(lo, hi)+2*m: return f"between {side} flippers", d
    return "unknown", d

def drains(Z, quiet=2.0):
    """Ball over: it got below the flippers (or down an outer side) and nothing ball-like moves above them afterwards."""
    left, right = chain(Z); L = Z["L"]; tipy = max(left[-1][1][1], right[0][1][1]); out = []; ox0, ox1 = left[0][0], right[-1][0]
    above = np.sort(np.concatenate([t[t[:, 2] < tipy-.3*L][:, 0] for t in Z["T"]] or [np.zeros(0)]))
    for t in sorted(Z["T"], key=lambda t: t[-1][0]):
        e, x, y = t[-1][:3]
        if y < t[0][2]+.3*L or e+quiet*FPS > Z["n"]: continue
        gone = "left outlane" if x < ox0[0] and y > ox0[1]-.6*L else "right outlane" if x > ox1[0] and y > ox1[1]-.6*L else None
        if y < tipy+.05*L and not gone: continue
        xy = t[:, 1:3]; path = np.hypot(*np.diff(xy, axis=0).T).sum(); net = max(np.hypot(*(xy-xy[0]).T).max(), 1)
        if path > 3.2*net: continue                                                      # shadows and reflections jitter, balls don't
        if not (ox0[0]-1.3*L < x < ox1[0]+1.3*L): continue                               # outside the playfield
        if not gone and y < tipy+.35*L: continue                                         # sitting on a flipper, not past it
        if ((above > e+6) & (above < e+quiet*FPS)).any(): continue
        side, d = passage(t, Z)
        if side is None and gone and y < tipy+.05*L and t[0][2] < y-.8*L: side = gone     # vanished under the apron at the side
        if side is None and t[0][2] < tipy-.3*L and ox0[0] < x < ox1[0]:                   # first seen already outside the flippers
            side = "left outlane" if t[0][1] < ox0[0] else "right outlane" if t[0][1] > ox1[0] else None
        if side is None:
            if not (ox0[0] < t[0][1] < ox1[0]): continue                                  # e.g. a hand on the lockdown bar
            if len(t) < 8: continue
            side = "unknown"
        if out and e-out[-1]["f"] < quiet*FPS:
            if side == "unknown": side = out[-1]["side"]
            out.pop()
        out.append(dict(f=e, t=t, side=side))
    return out
if __name__ == "__main__":
    n = sys.argv[1]; Z = track(n)
    if Z is None: print(n, "no facing flipper pair"); sys.exit()
    E = drains(Z); print(n, "tracks", len(Z["T"]), "drains", [(round(e["f"]/FPS, 1), e["side"], len(e["t"])) for e in E], "L", Z["L"].round(0)); x0, y0, w, h = Z["box"]; R = []
    for e in E[:9]:
        f = int(e["f"]); im = cv2.cvtColor(Z["F"][max(f-8, 0)], cv2.COLOR_GRAY2BGR)
        near = [t for t in Z["T"] if t[-1][0] > f-90 and t[0][0] <= f]
        for t in near: cv2.polylines(im, [np.int32(t[:, 1:3]-[x0, y0])], False, (0,255,255) if t is e["t"] else (255,160,0), 2)
        for p, q in sum(chain(Z), []): cv2.line(im, tuple(np.int32(p-[x0,y0])), tuple(np.int32(q-[x0,y0])), (0,255,0), 2)
        cv2.putText(im, f"{f/FPS:.1f}s {e['side']}", (6, 24), 0, .7, (0,0,255), 2); R.append(im)
    while len(R) % 3 or not R: R.append(np.zeros((h, w, 3), np.uint8))
    cv2.imwrite(f"out/d3/{n}.jpg", np.vstack([np.hstack(R[i:i+3]) for i in range(0, len(R), 3)]))
    pickle.dump(dict({k: v for k, v in Z.items() if k != "F"}, E=E), open(f"out/d3/{n}.pkl", "wb"))
