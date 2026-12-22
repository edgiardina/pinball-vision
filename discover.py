"""Video in, flippers and buttons out. No per-game input of any kind."""
import sys, os, json, pickle, time, cv2, numpy as np
import flippers, arms, states

def select(S):
    """Accept arms that behave like flippers, merge duplicates, group by button."""
    def val(a): return a["q"]*a["two"]*a["qual"]
    ok = sorted([a for a in S if a["L"] >= 10 and a["two"] >= .75 and a["qual"] >= .85 and a["share"] >= .4 and a["con"] >= .25 and a["hold"] >= .15
                 and val(a) >= .55 and len(a["press"]) >= 3], key=lambda a: -val(a)*a["L"]**.5)
    out = []
    for a in ok:
        k, st = False, np.zeros(len(a["s"]), bool)
        for i, q in enumerate(a["s"]): k = True if q > .35 else False if q < -.35 else k; st[i] = k
        a["st"] = st
        c = [abs(np.corrcoef(a["st"], o["st"])[0, 1]) for o in out]
        near = [np.hypot(a["px"]-o["px"], a["py"]-o["py"]) < 1.1*max(a["L"], o["L"]) for o in out]
        mids = [np.hypot(*(a["mid"]-o["mid"])) < .8*max(a["L"], o["L"]) for o in out]
        if any((n and r > .8) or m for n, r, m in zip(near, c, mids)): continue
        out.append(a)
    # Every flipper hangs off a button. The main facing pair defines the buttons; anything else must move with one of them.
    tip = lambda a: max(([a["px"]+a["L"]*np.cos(a[k]), a["py"]+a["L"]*np.sin(a[k])] for k in "ab"), key=lambda e: e[1])
    mid = lambda a: np.mean([[a["px"]+a["L"]*.5*np.cos(a[k]), a["py"]+a["L"]*.5*np.sin(a[k])] for k in "ab"], 0)
    best = None
    for a in out:
        for b in out:
            L = max(a["L"], b["L"]); ma, mb = mid(a), mid(b); dx, dy = mb[0]-ma[0], abs(mb[1]-ma[1])
            if a is b or not (.9*L < dx < 5*L) or dy > .7*L or min(a["L"], b["L"]) < .5*L: continue
            facing = (np.cos(a["a"])+np.cos(a["b"]) > 0)+(np.cos(b["a"])+np.cos(b["b"]) < 0)      # pivots on the outside
            if facing < 1: continue
            v = val(a)*val(b)*(1 if facing == 2 else .7)*(.4+.6*max(ma[1], mb[1])/540)*(1 if dx < 3.6*L else .7)
            if best is None or v > best[0]: best = (v, a, b)
    if best is None: return [[a] for a in out if val(a) > .85]
    B = [[best[1]], [best[2]]]; L = max(best[1]["L"], best[2]["L"])
    for a in out:
        if a is best[1] or a is best[2] or not .4*L < a["L"] < 1.6*L: continue
        r = [np.corrcoef(a["st"], g[0]["st"])[0, 1] for g in B]; k = int(np.argmax(np.abs(r))); a["r"] = float(r[k])
        if abs(r[k]) > .55:
            if r[k] < 0: a["st"] = ~a["st"]
            B[k].append(a)
    for g in B:
        # Rest is the position with the longest unbroken stretch: players cradle, but not for that long
        st = g[0]["st"]; e = np.flatnonzero(np.diff(st.astype(int)))+1; runs = np.split(st, e)
        dwell = [np.mean(sorted([len(r) for r in runs if r[0] == v])[-2:] or [0]) for v in (False, True)]
        for a in g:
            if dwell[1] > dwell[0]: a["st"] = ~a["st"]
            a["press"] = np.flatnonzero(a["st"][1:] & ~a["st"][:-1])+1
    return B

def run(n, dur=None):
    t = time.time(); path = f"{'data_new' if n.startswith('new_') else 'data'}/{n}.mkv"; ev, keep = flippers.events(path, dur=dur); F = []; look = {}
    for ch in (0, 1):
        C = flippers.cluster(ev[ch]); f, _ = arms.find(C)
        for a in f: a["ch"] = ch
        F += sorted(f, key=lambda a: -a["q"]*np.log(a["n"]+1))[:9]
        for c in C: look.setdefault((ch, c["x"], c["y"]), []).append(c["ev"])
    del ev
    S = states.follow(path, F, lambda a: max(look[(a["ch"], a["x"], a["y"])], key=len), dur=dur) if F else []
    for a in S:
        for k, v in (("px", 0), ("py", 0), ("x", 0), ("y", 0)): a[k] = a[k]-flippers.PAD
        a["mid"] = a["mid"]-flippers.PAD
    B = select(S); med = np.median(keep[::4], 0).astype(np.uint8); im = cv2.cvtColor(med, cv2.COLOR_GRAY2BGR)
    col = [(0,255,0), (0,160,255), (255,80,255), (255,255,0), (80,80,255)]
    for i, g in enumerate(B):
        for a in g:
            for k in "ab": cv2.line(im, (int(a["px"]), int(a["py"])), (int(a["px"]+a["L"]*np.cos(a[k])), int(a["py"]+a["L"]*np.sin(a[k]))), col[i%5], 2)
            cv2.circle(im, (int(a["px"]), int(a["py"])), 4, col[i%5], 2)
    cv2.putText(im, f"{n}: {sum(map(len,B))} flippers {len(B)} buttons", (8, 20), 0, .6, (0,255,255), 2); cv2.imwrite(f"out/{n}.final.jpg", im)
    pickle.dump(dict(B=B, S=S, sec=time.time()-t), open(f"out/{n}.final.pkl", "wb"))
    line = f"{n}: {sum(map(len,B))} flippers, {len(B)} buttons, presses {[len(g[0]['press']) for g in B]} | " + "; ".join("+".join("(%.0f,%.0f fit %.2f two %.2f q %.2f)" % (a["px"], a["py"], a["q"], a["two"], a["qual"]) for a in g) for g in B) + f" [{time.time()-t:.0f}s]"
    print(line, flush=True)
if __name__ == "__main__":
    for n in sys.argv[1:]:
        try: run(n)
        except Exception as e: print(f"{n}: ERROR {e!r}", flush=True)
