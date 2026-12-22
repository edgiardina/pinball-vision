"""Follow each candidate arm at full frame rate: which of its two positions is it in, and how sure are we?"""
import sys, pickle, numpy as np, cv2
from flippers import frames, W, H, R
from arms import arm

def follow(path, F, ev_of, fps=60, dur=None):
    """F: arms, each with a channel 'ch' and window centre in padded coordinates."""
    P = [[] for _ in F]; box = [(a["x"]-R, a["y"]-R) for a in F]
    for f in frames(path, fps, dur=dur):
        for p, a, (x, y) in zip(P, F, box): p.append(f[a["ch"]][y:y+2*R, x:x+2*R].copy())
    out = []
    for a, p, (x, y) in zip(F, P, box):
        p = np.stack(p); e = [(2*i, s) for i, s in ev_of(a) if 8 < 2*i < len(p)-8]
        A, B = arm(a["px"]-x, a["py"]-y, a["L"], a["w"], a["a"]), arm(a["px"]-x, a["py"]-y, a["L"], a["w"], a["b"])
        m = cv2.dilate((np.maximum(A, B) > .3).astype(np.uint8), np.ones((7, 7), np.uint8)) > 0
        X = p[:, m].astype(np.float32)
        if min(sum(q > 0 for _, q in e), sum(q < 0 for _, q in e)) < 1: continue   # never moved in this window
        # two states: just after a + event (or before a -) and the reverse
        u = np.median([X[i+1] if s > 0 else X[i-6] for i, s in e], 0); v = np.median([X[i-6] if s > 0 else X[i+1] for i, s in e], 0)
        for _ in range(3):
            M, D = (u+v)/2, u-v; Q = np.linalg.qr(np.stack([np.ones_like(M), M-M.mean(), D-D.mean()], 1))[0]
            B3 = np.stack([np.ones_like(M), M-M.mean(), D-D.mean()], 1); c = X@np.linalg.pinv(B3).T
            s = 2*c[:, 2]/np.maximum(c[:, 1], .2); r2 = 1-((X-c@B3.T)**2).sum(1)/(((X-X.mean(1, keepdims=True))**2).sum(1)+1e-3)
            hi, lo = (s > .6) & (r2 > .5), (s < -.6) & (r2 > .5)
            if hi.sum() < 8 or lo.sum() < 8: break
            u, v = np.median(X[hi][::max(1, hi.sum()//300)], 0), np.median(X[lo][::max(1, lo.sum()//300)], 0)
        up = s if (s > 0).mean() < .5 else -s                       # rest is where it spends most of its time
        contrast = np.abs(u-v).mean()/(X.std(1).mean()+1)
        st, k = np.zeros(len(up), bool), False
        for i, q in enumerate(up):
            k = True if q > .35 else False if q < -.35 else k; st[i] = k
        press = np.flatnonzero(st[1:] & ~st[:-1])+1; rel = np.flatnonzero(~st[1:] & st[:-1])+1
        seen = r2 > .5; share = float(seen.mean())
        if seen.sum() < 60: continue
        runs = [len(q) for q in np.split(st, np.flatnonzero(np.diff(st.astype(int)))+1)]; vals = [bool(q[0]) for q in np.split(st, np.flatnonzero(np.diff(st.astype(int)))+1)]
        hold = min(max([r for r, v in zip(runs, vals) if v == w] or [0]) for w in (True, False))
        out.append(dict(a, share=share, hold=hold/fps, s=up, r2=r2, press=press, rel=rel, two=float((np.abs(np.abs(up[seen])-1) < .35).mean()), qual=float(np.median(r2[seen])), q10=float(np.percentile(r2[seen], 10)), con=float(contrast), upfrac=float(st.mean()), u=u, v=v, mask=m, flipped=bool((s > 0).mean() >= .5)))
    return out

