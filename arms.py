"""Keep only clusters that look like a rigid arm swinging about a pivot; merge duplicates."""
import sys, pickle, cv2, numpy as np
from scipy.optimize import minimize
from flippers import R
G = np.mgrid[0:2*R, 0:2*R].astype(np.float32)

def arm(px, py, L, w, a):
    dx, dy = np.cos(a), np.sin(a); X, Y = G[1]-px, G[0]-py; t = np.clip(X*dx+Y*dy, 0, L)
    d = np.hypot(X-t*dx, Y-t*dy); return 1/(1+np.exp((d-w*(1-.35*t/L))/.7))

def score(p, T):
    px, py, L, w, a, b = p; sw = abs((a-b+np.pi) % (2*np.pi)-np.pi)
    if not (9 < L < 62 and 1.5 < w < 9 and .3 < sw < 1.6 and L/w > 2.2): return 0., None
    A, B = arm(px, py, L, w, a), arm(px, py, L, w, b); D = A-B
    m = cv2.dilate((np.maximum(A, B) > .3).astype(np.uint8), np.ones((9, 9), np.uint8)) > 0
    d, t = D[m], T[m]; return float((d*t).sum()/(np.linalg.norm(d)*np.linalg.norm(t)+1e-6)), m

def blobs(M):
    n, l, s, c = cv2.connectedComponentsWithStats(M.astype(np.uint8)); out = []
    for k in np.argsort(-s[1:, 4])[:2]+1 if n > 1 else []:
        if s[k, 4] < 25: continue
        y, x = np.nonzero(l == k); q = np.stack([x, y], 1).astype(float); m = q.mean(0); w, v = np.linalg.eigh(np.cov((q-m).T))
        out.append((m, v[:, 1]*2*np.sqrt(w[1])))
    return out

def fit(T):
    s = np.percentile(np.abs(T), 99.5)*.35; X = []
    simplex = lambda x, k: np.vstack([x]+[x+np.eye(6)[i]*k*[5,5,5,1.2,.2,.2][i] for i in range(6)])
    def go(x, n, k): return minimize(lambda p: -abs(score(p, T)[0]), x, method="Nelder-Mead", options=dict(maxfev=n, initial_simplex=simplex(x, k)))
    for mp, up in blobs(T > s):
        for mn, un in blobs(T < -s):
            for e in (1, -1):
                for f in (1, -1):
                    if np.hypot(*((mp+e*up)-(mn+f*un))) > 28: continue
                    c = ((mp+e*up)+(mn+f*un))/2; L = np.hypot(*(mp-c))+np.hypot(*(mn-c))
                    X.append(np.array([*c, L*.95, 3.5, np.arctan2(*(mp-c)[::-1]), np.arctan2(*(mn-c)[::-1])]))
    if not X: return 0., None
    q = sorted((go(x, 60, 1.) for x in X), key=lambda r: r.fun)[:3]
    if -q[0].fun < .5: return -q[0].fun, None
    r = min((go(r.x, 200, .5) for r in q), key=lambda r: r.fun); return -r.fun, r.x

def find(C, top=45, thr=.72):
    """Returns merged arms: pivot, length, width, rest and up angles (image coords, y down)."""
    A = []
    for c in C[:top]:
        q, p = fit(c["T"])
        if p is None: continue
        s, _ = score(p, c["T"]); a, b = p[4], p[5]
        if s < 0: a, b = b, a                          # a = position appearing on a + event for a bright arm
        A.append(dict(q=q, px=p[0]+c["x"]-R, py=p[1]+c["y"]-R, L=p[2], w=p[3], a=a, b=b, n=len(c["ev"]), T=c["T"], x=c["x"], y=c["y"]))
    ok = sorted([a for a in A if a["q"] > thr], key=lambda a: -a["q"]*np.log(a["n"])); out = []
    tip = lambda a, k: np.array([a["px"]+a["L"]*np.cos(a[k]), a["py"]+a["L"]*np.sin(a[k])])
    for a in ok:
        mid = (tip(a, "a")+tip(a, "b")+[a["px"], a["py"]])/3
        for o in out:
            if np.hypot(*(mid-o["mid"])) < .6*max(a["L"], o["L"]): o["n"] += a["n"]; break
        else: out.append(dict(a, mid=mid))
    return out, A

